use goblin::Object;
use log::debug;
use std::path::Path;
use strum::AsRefStr;

use crate::error::PlatformError;
use qtiva_common::Platform;

/// Detected CPU architecture.
#[derive(Debug, Clone, Copy, PartialEq, Eq, AsRefStr)]
pub enum Arch {
    #[strum(serialize = "x86_64")]
    X86_64,
    #[strum(serialize = "arm64")]
    Arm64,
}

/// Qt version extracted from binary dependencies.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct QtVersion {
    major: u32,
    minor: u32,
}

impl QtVersion {
    #[inline]
    pub const fn new(major: u32, minor: u32) -> QtVersion {
        Self { major, minor }
    }

    #[inline]
    pub const fn major(&self) -> u32 {
        self.major
    }

    #[inline]
    pub const fn minor(&self) -> u32 {
        self.minor
    }
}

/// Result of analyzing a desktop binary.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BinaryInfo {
    platform: Platform,
    arch: Arch,
    qt_version: Option<QtVersion>,
}

impl BinaryInfo {
    #[inline]
    pub const fn platform(&self) -> Platform {
        self.platform
    }

    #[inline]
    pub const fn arch(&self) -> Arch {
        self.arch
    }

    #[inline]
    pub const fn qt_version(&self) -> Option<&QtVersion> {
        match &self.qt_version {
            Some(v) => Some(v),
            None => None,
        }
    }

    /// Analyze a desktop binary (ELF, Mach-O, or PE) and extract platform info.
    pub fn analyze(binary_path: &Path) -> Result<Self, PlatformError> {
        if binary_path.as_os_str().is_empty() {
            return Err(PlatformError::EmptyPath);
        }

        if !binary_path.is_file() {
            return Err(PlatformError::BinaryNotFound(binary_path.into()));
        }

        debug!("Analyzing binary: {}", binary_path.display().to_string());

        let data = std::fs::read(binary_path).map_err(|e| PlatformError::Io {
            path: binary_path.to_path_buf(),
            source: e,
        })?;

        let object = Object::parse(&data).map_err(|e| PlatformError::ParseFailed {
            path: binary_path.to_path_buf(),
            reason: e.to_string(),
        })?;

        match object {
            Object::Elf(elf) => analyze_elf(&elf, binary_path, &data),
            Object::Mach(mach) => analyze_mach(&mach, binary_path),
            Object::PE(_pe) => analyze_pe(binary_path),
            _ => Err(PlatformError::UnsupportedFormat(binary_path.into())),
        }
    }
}

// ==========================================================================
// Binary file analyze
// ==========================================================================

/// ELF analysis (Linux)
fn analyze_elf(
    elf: &goblin::elf::Elf,
    path: &Path,
    _data: &[u8],
) -> Result<BinaryInfo, PlatformError> {
    let arch = match elf.header.e_machine {
        goblin::elf::header::EM_X86_64 => Arch::X86_64,
        goblin::elf::header::EM_AARCH64 => Arch::Arm64,
        other => return Err(PlatformError::UnknownElfArch(other)),
    };
    debug!("  ELF arch: {:?}", arch);

    // Extract NEEDED entries and RUNPATH/RPATH
    let needed: Vec<String> = elf.libraries.iter().map(|s| s.to_string()).collect();
    let rpaths: Vec<String> = elf
        .runpaths
        .iter()
        .chain(&elf.rpaths)
        .map(|p| p.to_string())
        .collect();

    debug!("  NEEDED: {:?}", needed);
    debug!("  RPATH/RUNPATH: {:?}", rpaths);

    let qt_version = detect_qt_version_from_elf_needed(&needed, &rpaths, path);
    debug!("  Qt version: {:?}", qt_version);

    Ok(BinaryInfo {
        platform: Platform::Linux,
        arch,
        qt_version,
    })
}

/// Mach-O analysis (macOS)
fn analyze_mach(mach: &goblin::mach::Mach, path: &Path) -> Result<BinaryInfo, PlatformError> {
    let macho_needed_libs =
        |macho: &goblin::mach::MachO| macho.libs.iter().map(|s| s.to_string()).collect::<Vec<_>>();
    let macho_rpaths = |macho: &goblin::mach::MachO| {
        macho
            .rpaths
            .iter()
            .map(|s| s.to_string())
            .collect::<Vec<_>>()
    };

    // Handle both single-arch and fat (universal) binaries
    let (cputype, libs, rpaths) = match mach {
        goblin::mach::Mach::Binary(macho) => {
            let ct = macho.header.cputype();
            let libs = macho_needed_libs(macho);
            let rps = macho_rpaths(macho);
            (ct, libs, rps)
        }
        goblin::mach::Mach::Fat(fat) => {
            let mut preferred_arm64: Option<(u32, Vec<String>, Vec<String>)> = None;
            let mut preferred_x86_64: Option<(u32, Vec<String>, Vec<String>)> = None;
            let mut fallback: Option<(u32, Vec<String>, Vec<String>)> = None;

            for entry in fat.into_iter() {
                let entry = entry.map_err(|e| PlatformError::ParseFailed {
                    path: path.into(),
                    reason: e.to_string(),
                })?;

                let macho = match entry {
                    goblin::mach::SingleArch::MachO(macho) => macho,
                    goblin::mach::SingleArch::Archive(_) => continue,
                };

                let ct = macho.header.cputype();
                let libs = macho_needed_libs(&macho);
                let rps = macho_rpaths(&macho);

                let item = (ct, libs, rps);

                match ct {
                    goblin::mach::cputype::CPU_TYPE_ARM64 => {
                        preferred_arm64 = Some(item);
                        // found most suitable arch
                        break;
                    }
                    goblin::mach::cputype::CPU_TYPE_X86_64 => {
                        if preferred_x86_64.is_none() {
                            preferred_x86_64 = Some(item);
                        }
                    }
                    _ => {
                        if fallback.is_none() {
                            fallback = Some(item);
                        }
                    }
                }
            }

            preferred_arm64
                .or(preferred_x86_64)
                .or(fallback)
                .ok_or_else(|| PlatformError::ParseFailed {
                    path: path.into(),
                    reason: "fat binary does not contain a supported Mach-O architecture".into(),
                })?
        }
    };

    let arch = match cputype {
        goblin::mach::cputype::CPU_TYPE_X86_64 => Arch::X86_64,
        goblin::mach::cputype::CPU_TYPE_ARM64 => Arch::Arm64,
        other => return Err(PlatformError::UnknownMachOArch(other as u32)),
    };
    debug!("  Mach-O arch: {:?}", arch);

    debug!("  Dylibs: {:?}", libs);
    debug!("  RPATHs: {:?}", rpaths);

    let qt_version = detect_qt_version_from_macho_deps(&libs, &rpaths);
    debug!("  Qt version: {:?}", qt_version);

    Ok(BinaryInfo {
        platform: Platform::MacOS,
        arch,
        qt_version,
    })
}

// PE analysis (Windows)
fn analyze_pe(path: &Path) -> Result<BinaryInfo, PlatformError> {
    // TODO: extract arch from PE header, Qt version from imports
    Err(PlatformError::LaunchNotSupported(format!(
        "Windows PE analysis not yet implemented: {}",
        path.display().to_string()
    )))
}

// ==========================================================================
// Linux: Qt version detection
// ==========================================================================

/// Detect Qt version from ELF NEEDED entries.
fn detect_qt_version_from_elf_needed(
    needed: &[String],
    rpaths: &[String],
    path: &Path,
) -> Option<QtVersion> {
    let major = detect_qt_major_from_elf_needed(needed)?;

    // Try to determine minor version by resolving the actual Qt library
    // file through RPATH/RUNPATH.
    let core_soname = format!("libQt{}Core.so.{}", major, major);
    let minor = resolve_qt_minor_from_elf_rpaths(&core_soname, rpaths, path);

    Some(QtVersion {
        major,
        minor: minor.unwrap_or(0),
    })
}

/// Extract Qt major version from ELF NEEDED entries.
fn detect_qt_major_from_elf_needed(needed: &[String]) -> Option<u32> {
    for lib in needed {
        // libQt6Core.so.6, libQt5Core.so.5, libQt5Core_arm64-v8a.so
        if let Some(rest) = lib.strip_prefix("libQt") {
            if let Some(ch) = rest.chars().next() {
                if ch.is_ascii_digit() {
                    let digit = ch.to_digit(10)?;
                    if rest[1..].starts_with("Core") {
                        return Some(digit);
                    }
                }
            }
        }
    }
    None
}

/// Try to resolve the Qt minor version by following RPATH entries.
fn resolve_qt_minor_from_elf_rpaths(
    core_soname: &str,
    rpaths: &[String],
    binary_path: &Path,
) -> Option<u32> {
    let binary_dir = binary_path.parent()?;
    for rpath in rpaths {
        // Resolve $ORIGIN / ${ORIGIN} to the binary's directory
        let resolved = rpath
            .replace("$ORIGIN", &binary_dir.display().to_string())
            .replace("${ORIGIN}", &binary_dir.display().to_string());

        let lib_path = std::path::Path::new(&resolved).join(core_soname);
        if !lib_path.exists() {
            continue;
        }

        // Resolve symlink chain to the real file
        let real = match std::fs::canonicalize(&lib_path) {
            Ok(p) => p,
            Err(_) => continue,
        };

        if let Some(minor) = extract_minor_from_elf_versioned_filename(real.to_str()?, core_soname)
        {
            return Some(minor);
        }
    }

    None
}

/// Extract minor version from a versioned library filename.
fn extract_minor_from_elf_versioned_filename(filename: &str, soname: &str) -> Option<u32> {
    let basename = filename.rsplit('/').next()?;
    // For example: "X.Y.Z"
    let rest = basename.strip_prefix(soname)?;
    // rest = ".Y.Z" or ".Y" or ""
    let rest = rest.strip_prefix('.')?;
    // rest = "Y.Z" or "Y"
    let minor_str = rest.split('.').next()?;
    minor_str.parse().ok()
}

// ==========================================================================
// macOS: Qt version detection
// ==========================================================================

/// Detect Qt version from Mach-O dependency paths.
fn detect_qt_version_from_macho_deps(libs: &[String], rpaths: &[String]) -> Option<QtVersion> {
    // Look for QtCore framework or dylib in dependencies
    // Patterns: @rpath/QtCore.framework/..., @rpath/libQt6Core.6.dylib
    let mut major = None;
    for lib in libs {
        if lib.contains("QtCore.framework") {
            // Framework path: could be Qt5 or Qt6. Detect from other deps or rpath.
            // Qt6 frameworks: @rpath/QtCore.framework/Versions/A/QtCore
            // Qt5 frameworks: same structure
            // Look for Qt6 or Qt5 prefix in other deps to disambiguate
            major = detect_qt_major_from_macho_deps(libs);
            break;
        }
        if let Some(m) = extract_qt_major_from_macho_dylib(lib) {
            major = Some(m);
            break;
        }
    }
    let major = major?;

    // Try to determine minor version from rpaths
    let minor = resolve_qt_minor_from_macho_rpaths(rpaths, major);

    Some(QtVersion {
        major,
        minor: minor.unwrap_or(0),
    })
}

/// Extract Qt major version from Mach-O dependency names.
fn detect_qt_major_from_macho_deps(libs: &[String]) -> Option<u32> {
    for lib in libs {
        if let Some(m) = extract_qt_major_from_macho_dylib(lib) {
            return Some(m);
        }
        if let Some(m) = extract_qt_major_from_framework_path(lib) {
            return Some(m);
        }
    }
    None
}

/// Try to extract Qt major from a Mach-O dylib path like `@rpath/libQtXCore.X.dylib`.
fn extract_qt_major_from_macho_dylib(dep: &str) -> Option<u32> {
    // @rpath/libQtXCore.X.dylib -> "X"
    let filename = dep.rsplit('/').next()?;
    let rest = filename.strip_prefix("libQt")?;
    let ch = rest.chars().next()?;
    if ch.is_ascii_digit() && rest[1..].starts_with("Core") {
        return ch.to_digit(10);
    }
    None
}

/// Try to extract Qt major from a framework path.
///
/// `@rpath/QtCore.framework/Versions/5/QtCore` -> Some(5)
/// `@rpath/QtCore.framework/Versions/6/QtCore` -> Some(6)
/// `@rpath/QtCore.framework/Versions/A/QtCore` -> None (ambiguous)
fn extract_qt_major_from_framework_path(dep: &str) -> Option<u32> {
    let after_fw = dep.split(".framework/Versions/").nth(1)?;
    let version_str = after_fw.split('/').next()?;
    version_str.parse::<u32>().ok()
}

/// Try to resolve the Qt minor version from Mach-O RPATH entries.
fn resolve_qt_minor_from_macho_rpaths(rpaths: &[String], qt_major: u32) -> Option<u32> {
    // Look for version info in the rpath itself
    for rpath in rpaths {
        if let Some(minor) = extract_minor_from_macho_rpath(rpath, qt_major) {
            return Some(minor);
        }
    }
    None
}

/// Extract Qt minor version from an RPATH that contains a Qt version.
fn extract_minor_from_macho_rpath(rpath: &str, qt_major: u32) -> Option<u32> {
    // Look for patterns like "X.Y.Z", "X.Y" in the path
    let major_str = qt_major.to_string();
    for segment in rpath.split('/') {
        // Try matching "Qt-X.Y.Z" or "qt-X.Y.Z" or just "X.Y.Z"
        let version_part = segment
            .strip_prefix("Qt-")
            .or_else(|| segment.strip_prefix("qt-"))
            .unwrap_or(segment);

        if let Some(rest) = version_part.strip_prefix(&major_str) {
            if let Some(rest) = rest.strip_prefix('.') {
                if let Some(minor_str) = rest.split('.').next() {
                    if let Ok(minor) = minor_str.parse::<u32>() {
                        return Some(minor);
                    }
                }
            }
        }
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn detect_qt6_from_needed() {
        let needed = vec!["libQt6Core.so.6".into(), "libQt6Gui.so.6".into()];
        assert_eq!(detect_qt_major_from_elf_needed(&needed), Some(6));
    }

    #[test]
    fn detect_qt5_from_needed() {
        let needed = vec!["libQt5Core.so.5".into(), "libQt5Gui.so.5".into()];
        assert_eq!(detect_qt_major_from_elf_needed(&needed), Some(5));
    }

    #[test]
    fn detect_qt5_android_from_needed() {
        let needed = vec!["libQt5Core_arm64-v8a.so".into()];
        assert_eq!(detect_qt_major_from_elf_needed(&needed), Some(5));
    }

    #[test]
    fn no_qt_from_needed() {
        let needed = vec!["libc.so.6".into(), "libstdc++.so.6".into()];
        assert_eq!(detect_qt_major_from_elf_needed(&needed), None);
    }

    #[test]
    fn minor_from_versioned_filename() {
        assert_eq!(
            extract_minor_from_elf_versioned_filename(
                "/opt/lib/libQt6Core.so.6.8.3",
                "libQt6Core.so.6"
            ),
            Some(8)
        );
    }

    #[test]
    fn minor_from_versioned_filename_short() {
        assert_eq!(
            extract_minor_from_elf_versioned_filename(
                "/opt/lib/libQt6Core.so.6.8",
                "libQt6Core.so.6"
            ),
            Some(8)
        );
    }

    #[test]
    fn minor_from_versioned_filename_no_minor() {
        assert_eq!(
            extract_minor_from_elf_versioned_filename(
                "/opt/lib/libQt6Core.so.6",
                "libQt6Core.so.6"
            ),
            None
        );
    }

    #[test]
    fn minor_from_rpath() {
        assert_eq!(
            extract_minor_from_macho_rpath("/opt/Qt-6.8.3/lib", 6),
            Some(8)
        );
    }

    #[test]
    fn minor_from_rpath_qt5() {
        assert_eq!(
            extract_minor_from_macho_rpath("/opt/Qt-5.15.18/lib", 5),
            Some(15)
        );
    }

    #[test]
    fn minor_from_rpath_no_match() {
        assert_eq!(extract_minor_from_macho_rpath("/usr/lib", 6), None);
    }

    #[test]
    fn macho_qt6_from_dylib_dep() {
        assert_eq!(
            extract_qt_major_from_macho_dylib("@rpath/libQt6Core.6.dylib"),
            Some(6)
        );
    }

    #[test]
    fn macho_qt5_from_deps() {
        let libs = vec![
            "@rpath/QtCore.framework/Versions/5/QtCore".into(),
            "@rpath/QtWidgets.framework/Versions/5/QtWidgets".into(),
        ];
        assert_eq!(detect_qt_major_from_macho_deps(&libs), Some(5));
    }

    #[test]
    fn macho_qt6_from_framework_path() {
        assert_eq!(
            extract_qt_major_from_framework_path("@rpath/QtCore.framework/Versions/A/QtCore"),
            None
        );
    }
}
