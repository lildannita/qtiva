use goblin::Object;
use log::debug;
use std::path::Path;

use crate::error::PlatformError;
use qtiva_common::{Arch, Platform, QtVersion};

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
    let (cputype, libs, rpaths, dylib_versions) = match mach {
        goblin::mach::Mach::Binary(macho) => {
            let ct = macho.header.cputype();
            let libs = macho_needed_libs(macho);
            let rps = macho_rpaths(macho);
            let vers = collect_dylib_versions(macho);
            (ct, libs, rps, vers)
        }
        goblin::mach::Mach::Fat(fat) => {
            let mut preferred_arm64: Option<(u32, Vec<String>, Vec<String>, Vec<u32>)> = None;
            let mut preferred_x86_64: Option<(u32, Vec<String>, Vec<String>, Vec<u32>)> = None;
            let mut fallback: Option<(u32, Vec<String>, Vec<String>, Vec<u32>)> = None;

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
                let vers = collect_dylib_versions(&macho);

                let item = (ct, libs, rps, vers);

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

    let qt_version = detect_qt_version_from_macho_deps(&libs, &dylib_versions, &rpaths);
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

    Some(QtVersion::new(major, minor.unwrap_or(0)))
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

/// Collect `current_version` from each dylib load command.
fn collect_dylib_versions(macho: &goblin::mach::MachO) -> Vec<u32> {
    use goblin::mach::load_command::CommandVariant;
    let mut versions = Vec::new();
    for lc in &macho.load_commands {
        match &lc.command {
            CommandVariant::LoadDylib(cmd)
            | CommandVariant::LoadWeakDylib(cmd)
            | CommandVariant::ReexportDylib(cmd)
            | CommandVariant::LazyLoadDylib(cmd)
            | CommandVariant::LoadUpwardDylib(cmd) => {
                // `current_version` is a packed `u32`: `(major << 16) | (minor << 8) | patch`
                versions.push(cmd.dylib.current_version);
            }
            _ => {}
        }
    }
    versions
}

/// Unpack a Mach-O `current_version` u32 into (major, minor, patch).
fn unpack_macho_version(packed: u32) -> (u32, u32, u32) {
    let major = (packed >> 16) & 0xFF;
    let minor = (packed >> 8) & 0xFF;
    let patch = packed & 0xFF;
    (major, minor, patch)
}

/// Check if a dylib path refers to QtCore
fn is_qt_core_dep(lib: &str) -> bool {
    // Framework: @rpath/QtCore.framework/Versions/A/QtCore
    if lib.contains("QtCore.framework") {
        return true;
    }
    // Dylib: @rpath/libQt6Core.6.dylib or libQt5Core.5.dylib
    let filename = lib.rsplit('/').next().unwrap_or(lib);
    if let Some(rest) = filename.strip_prefix("libQt") {
        if rest.chars().next().is_some_and(|c| c.is_ascii_digit()) && rest[1..].starts_with("Core")
        {
            return true;
        }
    }
    false
}

/// Detect Qt version from Mach-O dependency paths and their `current_version`
fn detect_qt_version_from_macho_deps(
    libs: &[String],
    dylib_versions: &[u32],
    rpaths: &[String],
) -> Option<QtVersion> {
    // Primary: find QtCore in libs and read its current_version.
    // libs[0] is "self", so dylib_versions[i] corresponds to libs[i+1].
    for (i, lib) in libs.iter().enumerate().skip(1) {
        if is_qt_core_dep(lib) {
            let version_idx = i - 1;
            if let Some(&packed) = dylib_versions.get(version_idx) {
                let (major, minor, _patch) = unpack_macho_version(packed);
                if major == 5 || major == 6 {
                    debug!(
                        "  Qt version from LC_LOAD_DYLIB current_version: {}.{}",
                        major, minor
                    );
                    return Some(QtVersion::new(major, minor));
                }
            }
        }
    }

    // Fallback: try to detect from RPATH or dylib filename patterns.
    let major = detect_qt_major_from_macho_deps_fallback(libs)?;
    let minor = resolve_qt_minor_from_macho_rpaths(rpaths, major);
    Some(QtVersion::new(major, minor.unwrap_or(0)))
}

/// Fallback: extract Qt major version from Mach-O dependency names.
fn detect_qt_major_from_macho_deps_fallback(libs: &[String]) -> Option<u32> {
    for lib in libs {
        if let Some(m) = extract_qt_major_from_macho_dylib(lib) {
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
    fn unpack_version_qt658() {
        // Qt 6.5.8: (6 << 16) | (5 << 8) | 8 = 0x00060508
        let packed = (6 << 16) | (5 << 8) | 8;
        assert_eq!(unpack_macho_version(packed), (6, 5, 8));
    }

    #[test]
    fn unpack_version_qt683() {
        let packed = (6 << 16) | (8 << 8) | 3;
        assert_eq!(unpack_macho_version(packed), (6, 8, 3));
    }

    #[test]
    fn unpack_version_qt51518() {
        let packed = (5 << 16) | (15 << 8) | 18;
        assert_eq!(unpack_macho_version(packed), (5, 15, 18));
    }

    #[test]
    fn unpack_version_zero() {
        assert_eq!(unpack_macho_version(0), (0, 0, 0));
    }

    #[test]
    fn qt_core_framework_path() {
        assert!(is_qt_core_dep("@rpath/QtCore.framework/Versions/A/QtCore"));
    }

    #[test]
    fn qt_core_framework_numeric_version() {
        assert!(is_qt_core_dep("@rpath/QtCore.framework/Versions/5/QtCore"));
    }

    #[test]
    fn qt6_core_dylib() {
        assert!(is_qt_core_dep("@rpath/libQt6Core.6.dylib"));
    }

    #[test]
    fn qt5_core_dylib() {
        assert!(is_qt_core_dep("@rpath/libQt5Core.5.dylib"));
    }

    #[test]
    fn not_qt_core() {
        assert!(!is_qt_core_dep(
            "@rpath/QtWidgets.framework/Versions/A/QtWidgets"
        ));
        assert!(!is_qt_core_dep("/usr/lib/libc++.1.dylib"));
        assert!(!is_qt_core_dep("self"));
    }

    // === Mach-O: detect_qt_version_from_macho_deps with current_version ===

    #[test]
    fn detect_qt6_from_framework_current_version() {
        // Simulates: libs[0]="self", libs[1]="@rpath/QtCore.framework/Versions/A/QtCore"
        // dylib_versions[0] = packed Qt 6.5.8
        let libs = vec![
            "self".into(),
            "@rpath/QtWidgets.framework/Versions/A/QtWidgets".into(),
            "@rpath/QtGui.framework/Versions/A/QtGui".into(),
            "@rpath/QtCore.framework/Versions/A/QtCore".into(),
            "/usr/lib/libc++.1.dylib".into(),
        ];
        let versions = vec![
            (6 << 16) | (5 << 8) | 8, // QtWidgets 6.5.8
            (6 << 16) | (5 << 8) | 8, // QtGui 6.5.8
            (6 << 16) | (5 << 8) | 8, // QtCore 6.5.8
            (1 << 16) | (0 << 8) | 0, // libc++ 1.0.0
        ];
        let rpaths = vec!["/Users/user/qt/Qt-6.5.8/lib".into()];

        let qt = detect_qt_version_from_macho_deps(&libs, &versions, &rpaths);
        assert_eq!(qt, Some(QtVersion::new(6, 5)));
    }

    #[test]
    fn detect_qt5_from_framework_current_version() {
        let libs = vec![
            "self".into(),
            "@rpath/QtCore.framework/Versions/5/QtCore".into(),
        ];
        let versions = vec![
            (5 << 16) | (15 << 8) | 18, // QtCore 5.15.18
        ];
        let rpaths = vec![];

        let qt = detect_qt_version_from_macho_deps(&libs, &versions, &rpaths);
        assert_eq!(qt, Some(QtVersion::new(5, 15)));
    }

    #[test]
    fn detect_qt6_from_framework_version_a() {
        // The key test: Versions/A is NOT a Qt version number,
        // but current_version correctly identifies Qt 6.8.3.
        let libs = vec![
            "self".into(),
            "@rpath/QtCore.framework/Versions/A/QtCore".into(),
        ];
        let versions = vec![
            (6 << 16) | (8 << 8) | 3, // QtCore 6.8.3
        ];
        let rpaths = vec![];

        let qt = detect_qt_version_from_macho_deps(&libs, &versions, &rpaths);
        assert_eq!(qt, Some(QtVersion::new(6, 8)));
    }

    #[test]
    fn detect_qt_from_dylib_current_version() {
        let libs = vec!["self".into(), "@rpath/libQt6Core.6.dylib".into()];
        let versions = vec![(6 << 16) | (8 << 8) | 3];
        let rpaths = vec![];

        let qt = detect_qt_version_from_macho_deps(&libs, &versions, &rpaths);
        assert_eq!(qt, Some(QtVersion::new(6, 8)));
    }

    #[test]
    fn fallback_to_rpath_when_no_current_version() {
        // current_version is 0 (unset) — fall back to RPATH detection
        let libs = vec!["self".into(), "@rpath/libQt6Core.6.dylib".into()];
        let versions = vec![0u32];
        let rpaths = vec!["/opt/Qt-6.8.3/lib".into()];

        let qt = detect_qt_version_from_macho_deps(&libs, &versions, &rpaths);
        assert_eq!(qt, Some(QtVersion::new(6, 8)));
    }

    #[test]
    fn no_qt_deps_returns_none() {
        let libs = vec![
            "self".into(),
            "/usr/lib/libc++.1.dylib".into(),
            "/usr/lib/libSystem.B.dylib".into(),
        ];
        let versions = vec![(1 << 16) | (0 << 8) | 0, (1 << 16) | (0 << 8) | 0];
        let rpaths = vec![];

        let qt = detect_qt_version_from_macho_deps(&libs, &versions, &rpaths);
        assert_eq!(qt, None);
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
}
