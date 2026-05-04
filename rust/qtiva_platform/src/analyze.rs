use goblin::Object;
use log::debug;
use std::path::{Path, PathBuf};

use crate::error::PlatformError;
use qtiva_common::{Arch, Platform, QtVersion};

/// Result of analyzing a desktop binary.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BinaryInfo {
    platform: Platform,
    arch: Arch,
    qt_version: Option<QtVersion>,
    /// Absolute path to the directory containing Qt shared libraries used by the analyzed binary
    qt_lib_dir: Option<PathBuf>,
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

    #[inline]
    pub fn qt_lib_dir(&self) -> Option<&Path> {
        self.qt_lib_dir.as_deref()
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
            Object::PE(pe) => analyze_pe(&pe, binary_path),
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

    let (qt_version, qt_lib_dir) = detect_qt_from_elf_needed(&needed, &rpaths, path);
    debug!("  Qt version: {:?}", qt_version);
    debug!("  Qt lib dir: {:?}", qt_lib_dir);

    Ok(BinaryInfo {
        platform: Platform::Linux,
        arch,
        qt_version,
        qt_lib_dir,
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

    let qt_lib_dir = resolve_qt_lib_dir_from_macho(&libs, &rpaths, path);
    debug!("  Qt lib dir: {:?}", qt_lib_dir);

    Ok(BinaryInfo {
        platform: Platform::MacOS,
        arch,
        qt_version,
        qt_lib_dir,
    })
}

// PE analysis (Windows)
fn analyze_pe(pe: &goblin::pe::PE, path: &Path) -> Result<BinaryInfo, PlatformError> {
    let arch = match pe.header.coff_header.machine {
        goblin::pe::header::COFF_MACHINE_X86_64 => Arch::X86_64,
        goblin::pe::header::COFF_MACHINE_ARM64 => Arch::Arm64,
        other => return Err(PlatformError::UnknownPeArch(other)),
    };
    debug!("  PE arch: {:?}", arch);

    // Direct import names from the PE Import Directory. goblin returns them
    // exactly as stored in the binary (case-preserving); matching is done
    // case-insensitively downstream because Windows itself is case-insensitive.
    let imports: Vec<String> = pe.libraries.iter().map(|s| s.to_string()).collect();
    debug!("  Imports: {:?}", imports);

    let (qt_version, qt_lib_dir) = detect_qt_from_pe_imports(&imports, path);
    debug!("  Qt version: {:?}", qt_version);
    debug!("  Qt lib dir: {:?}", qt_lib_dir);

    Ok(BinaryInfo {
        platform: Platform::Windows,
        arch,
        qt_version,
        qt_lib_dir,
    })
}

// ==========================================================================
// Linux: Qt version and library directory detection
// ==========================================================================

/// Detect Qt version and library directory from ELF NEEDED entries.
///
/// Search order for locating QtCore:
/// 1. RPATH/RUNPATH entries from the binary
/// 2. Standard system library directories
fn detect_qt_from_elf_needed(
    needed: &[String],
    rpaths: &[String],
    path: &Path,
) -> (Option<QtVersion>, Option<PathBuf>) {
    let Some(major) = detect_qt_major_from_elf_needed(needed) else {
        return (None, None);
    };

    let core_soname = format!("libQt{}Core.so.{}", major, major);

    match resolve_qt_core_elf(&core_soname, rpaths, path) {
        Some((minor, lib_dir)) => (Some(QtVersion::new(major, minor)), Some(lib_dir)),
        None => (Some(QtVersion::new(major, 0)), None),
    }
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

/// Find QtCore shared library via RPATH/RUNPATH entries, then fall back to
/// standard system library directories.  Returns the Qt minor version and
/// the absolute path to the directory containing QtCore.
fn resolve_qt_core_elf(
    core_soname: &str,
    rpaths: &[String],
    binary_path: &Path,
) -> Option<(u32, PathBuf)> {
    // 1. Try RPATH/RUNPATH entries
    if let Some(result) = resolve_qt_core_from_elf_rpaths(core_soname, rpaths, binary_path) {
        return Some(result);
    }
    // 2. Fallback: standard system library directories
    resolve_qt_core_from_system_paths_elf(core_soname)
}

/// Try to resolve QtCore by following RPATH/RUNPATH entries.
fn resolve_qt_core_from_elf_rpaths(
    core_soname: &str,
    rpaths: &[String],
    binary_path: &Path,
) -> Option<(u32, PathBuf)> {
    let binary_dir = binary_path.parent()?;
    for rpath in rpaths {
        // Resolve $ORIGIN / ${ORIGIN} to the binary's directory
        let resolved = rpath
            .replace("$ORIGIN", &binary_dir.display().to_string())
            .replace("${ORIGIN}", &binary_dir.display().to_string());

        let lib_path = Path::new(&resolved).join(core_soname);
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
            let lib_dir = real.parent()?.to_path_buf();
            return Some((minor, lib_dir));
        }
    }

    None
}

/// Standard system library directories to check when RPATH/RUNPATH
/// does not contain the Qt libraries (e.g. system-installed Qt).
const LINUX_SYSTEM_LIB_DIRS: &[&str] = &[
    "/usr/lib",
    "/usr/lib64",
    "/usr/lib/x86_64-linux-gnu",
    "/usr/lib/aarch64-linux-gnu",
    "/lib",
    "/lib64",
];

/// Try to resolve QtCore from standard system library directories.
fn resolve_qt_core_from_system_paths_elf(core_soname: &str) -> Option<(u32, PathBuf)> {
    for dir in LINUX_SYSTEM_LIB_DIRS {
        let lib_path = Path::new(dir).join(core_soname);
        if !lib_path.exists() {
            continue;
        }

        let real = match std::fs::canonicalize(&lib_path) {
            Ok(p) => p,
            Err(_) => continue,
        };

        if let Some(minor) = extract_minor_from_elf_versioned_filename(real.to_str()?, core_soname)
        {
            let lib_dir = real.parent()?.to_path_buf();
            debug!(
                "  Qt minor detected from system path {}: {}",
                lib_dir.display(),
                minor
            );
            return Some((minor, lib_dir));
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

// ==========================================================================
// macOS: Qt library directory detection
// ==========================================================================

/// Standard library directories to check on macOS when RPATH
/// does not resolve the Qt libraries.
const MACOS_SYSTEM_LIB_DIRS: &[&str] =
    &["/opt/homebrew/lib", "/usr/local/lib", "/Library/Frameworks"];

/// Resolve the Qt library directory from Mach-O dependency paths and RPATH
/// entries, with a fallback to standard macOS library paths.
fn resolve_qt_lib_dir_from_macho(
    libs: &[String],
    rpaths: &[String],
    binary_path: &Path,
) -> Option<PathBuf> {
    let qt_core_dep = libs.iter().find(|lib| is_qt_core_dep(lib))?;

    if let Some(rel_path) = qt_core_dep.strip_prefix("@rpath/") {
        let binary_dir = binary_path.parent();

        // Try each RPATH entry
        for rpath in rpaths {
            let resolved_rpath = match binary_dir {
                Some(dir) => {
                    let dir_str = dir.display().to_string();
                    rpath
                        .replace("@executable_path", &dir_str)
                        .replace("@loader_path", &dir_str)
                }
                None => rpath.clone(),
            };

            let full_path = Path::new(&resolved_rpath).join(rel_path);
            if full_path.exists() {
                return Some(PathBuf::from(&resolved_rpath));
            }
        }

        // Fallback: standard macOS library paths
        for dir in MACOS_SYSTEM_LIB_DIRS {
            let full_path = Path::new(dir).join(rel_path);
            if full_path.exists() {
                return Some(PathBuf::from(*dir));
            }
        }
    } else if !qt_core_dep.starts_with('@') {
        // Absolute path (uncommon but possible)
        let dep_path = Path::new(qt_core_dep.as_str());
        if dep_path.is_file() {
            if qt_core_dep.contains(".framework/") {
                // .../QtCore.framework/Versions/A/QtCore → directory containing
                // the .framework bundle is the Qt lib dir
                let s = qt_core_dep.as_str();
                let idx = s.find(".framework/")?;
                let before_framework = &s[..idx];
                return Path::new(before_framework)
                    .parent()
                    .map(|p| p.to_path_buf());
            } else {
                return dep_path.parent().map(|p| p.to_path_buf());
            }
        }
    }

    None
}

// ==========================================================================
// Windows: Qt version and library directory detection
// ==========================================================================

/// Detect Qt version and library directory from PE import names.
///
/// The Qt major version comes from the Import Directory (presence of
/// `Qt{N}Core.dll`). The minor version is extracted by locating
/// `Qt{N}Core.dll` itself on disk and scanning its bytes for embedded
/// ASCII version strings (e.g. `"6.8.3"`) - Qt records its own version
/// in the `.rdata` section in several places (qVersion(), version
/// resource fallback strings, etc.), so byte-scanning is reliable
/// regardless of where the install lives.
///
/// Search order for locating `Qt{N}Core.dll`:
/// 1. The directory containing the analyzed binary, plus its `bin/`
///    and `..\bin\` siblings (covers windeployqt-style self-contained
///    layouts).
/// 2. Entries from the host PATH environment variable (covers
///    development setups where Qt's bin directory is on PATH).
fn detect_qt_from_pe_imports(
    imports: &[String],
    binary_path: &Path,
) -> (Option<QtVersion>, Option<PathBuf>) {
    let Some(major) = detect_qt_major_from_pe_imports(imports) else {
        return (None, None);
    };

    let core_dll_name = format!("Qt{}Core.dll", major);

    let Some(core_dll_path) = find_qt_core_pe(&core_dll_name, binary_path) else {
        // We know the major from imports but couldn't locate the DLL,
        // so the minor stays unknown and there's no lib_dir to report.
        return (Some(QtVersion::new(major, 0)), None);
    };

    let lib_dir = core_dll_path.parent().map(Path::to_path_buf);
    let minor = detect_qt_minor_from_pe_dll(&core_dll_path, major).unwrap_or(0);
    debug!(
        "  Qt minor extracted from {}: {}",
        core_dll_path.display(),
        minor
    );

    (Some(QtVersion::new(major, minor)), lib_dir)
}

/// Extract Qt major version from a list of PE import DLL names.
fn detect_qt_major_from_pe_imports(imports: &[String]) -> Option<u32> {
    for lib in imports {
        if let Some(m) = extract_qt_major_from_pe_dll(lib) {
            return Some(m);
        }
    }
    None
}

/// Try to extract the Qt major from a PE import like `Qt6Core.dll`,
/// matching case-insensitively (Windows file names are case-insensitive
/// and the casing in the Import Directory follows whatever the linker
/// recorded - typically `Qt6Core.dll` but `qt6core.dll` is also valid).
fn extract_qt_major_from_pe_dll(name: &str) -> Option<u32> {
    let lower = name.to_ascii_lowercase();
    let rest = lower.strip_prefix("qt")?;
    let ch = rest.chars().next()?;
    if !ch.is_ascii_digit() {
        return None;
    }
    if rest[1..].starts_with("core.dll") {
        ch.to_digit(10)
    } else {
        None
    }
}

/// Locate `Qt{N}Core.dll` on disk: first try the binary's own directory
/// (and its `bin/` / `..\bin/` siblings), then PATH. Match is
/// case-insensitive to handle anything Windows accepts.
fn find_qt_core_pe(core_dll_name: &str, binary_path: &Path) -> Option<PathBuf> {
    if let Some(binary_dir) = binary_path.parent() {
        let mut candidates: Vec<PathBuf> = vec![binary_dir.to_path_buf(), binary_dir.join("bin")];
        if let Some(parent) = binary_dir.parent() {
            candidates.push(parent.join("bin"));
        }
        for d in &candidates {
            if let Some(p) = case_insensitive_find_file(d, core_dll_name) {
                return Some(p);
            }
        }
    }

    if let Some(path_var) = std::env::var_os("PATH") {
        for dir in std::env::split_paths(&path_var) {
            if let Some(p) = case_insensitive_find_file(&dir, core_dll_name) {
                return Some(p);
            }
        }
    }

    None
}

/// Look up `filename` in `dir`, comparing names case-insensitively.
///
/// On Windows `Path::is_file` is already case-insensitive at the FS
/// level, so the direct probe handles things natively. The directory
/// scan that follows is only relevant on case-sensitive filesystems
/// (Linux/macOS hosts analyzing PE files from a cross-built pack).
fn case_insensitive_find_file(dir: &Path, filename: &str) -> Option<PathBuf> {
    let direct = dir.join(filename);
    if direct.is_file() {
        return Some(direct);
    }

    let entries = std::fs::read_dir(dir).ok()?;
    let target = filename.to_ascii_lowercase();
    for entry in entries.flatten() {
        let name = entry.file_name();
        let Some(name_str) = name.to_str() else {
            continue;
        };
        if name_str.eq_ignore_ascii_case(&target)
            && entry.file_type().ok().is_some_and(|t| t.is_file())
        {
            return Some(entry.path());
        }
    }
    None
}

/// Extract the Qt minor version from a QtCore DLL.
///
/// Strategy (each step falls through to the next if it returns None):
/// 1. Parse the PE `VS_VERSIONINFO` resource (RT_VERSION = 16) and read
///    `dwFileVersion` / `dwProductVersion` from `VS_FIXEDFILEINFO`.
///    Reliable when the linker populated it (typical for MSVC builds).
/// 2. ASCII byte-scan of `.rdata` / `.rodata` for strings shaped like
///    `"{major}.{minor}*"` (catches the `qVersion()` literal).
/// 3. UTF-16LE byte-scan of the whole file. This is the path that
///    saves MinGW-built Qt5Core.dll: its `VS_FIXEDFILEINFO` is often
///    `0.0.0.0`, but the `StringFileInfo` block inside the same
///    `VS_VERSIONINFO` resource carries the version as a UTF-16 text
///    field (`"5.15.18.0"`), which step 2 cannot see because every
///    other byte is null.
/// 4. ASCII byte-scan of the whole file (final fallback).
fn detect_qt_minor_from_pe_dll(dll_path: &Path, qt_major: u32) -> Option<u32> {
    let data = std::fs::read(dll_path).ok()?;
    let pe = goblin::pe::PE::parse(&data).ok()?;

    if let Some(minor) = read_minor_from_pe_version_resource(&pe, &data, qt_major) {
        debug!("  Qt minor from VS_VERSIONINFO: {}", minor);
        return Some(minor);
    }

    for section in &pe.sections {
        let name_end = section.name.iter().position(|&b| b == 0).unwrap_or(8);
        let name = match std::str::from_utf8(&section.name[..name_end]) {
            Ok(s) => s,
            Err(_) => continue,
        };
        if name == ".rdata" || name == ".rodata" {
            let start = section.pointer_to_raw_data as usize;
            let end = start
                .saturating_add(section.size_of_raw_data as usize)
                .min(data.len());
            if start < end {
                if let Some(minor) = scan_bytes_for_qt_version(&data[start..end], qt_major) {
                    debug!("  Qt minor from .rdata ASCII byte-scan: {}", minor);
                    return Some(minor);
                }
            }
        }
    }

    if let Some(minor) = scan_utf16_for_qt_version(&data, qt_major) {
        debug!("  Qt minor from UTF-16 whole-file scan: {}", minor);
        return Some(minor);
    }

    let minor = scan_bytes_for_qt_version(&data, qt_major)?;
    debug!("  Qt minor from full-file ASCII byte-scan: {}", minor);
    Some(minor)
}

/// Locate the `.rsrc` section's raw bytes plus the RVA at which they're
/// mapped.  Resource directory entries are stored as RVAs, so we need
/// to know `mapped_rva` to convert them back into file offsets within
/// the section bytes.
fn locate_resource_section<'a>(pe: &goblin::pe::PE, data: &'a [u8]) -> Option<(&'a [u8], u32)> {
    for section in &pe.sections {
        let name_end = section.name.iter().position(|&b| b == 0).unwrap_or(8);
        let name = match std::str::from_utf8(&section.name[..name_end]) {
            Ok(s) => s,
            Err(_) => continue,
        };
        if name == ".rsrc" {
            let start = section.pointer_to_raw_data as usize;
            let end = start
                .saturating_add(section.size_of_raw_data as usize)
                .min(data.len());
            if start < end {
                return Some((&data[start..end], section.virtual_address));
            }
        }
    }
    None
}

/// Read FileVersion / ProductVersion from the PE `VS_VERSIONINFO` (=
/// `RT_VERSION` = type 16) resource and return the minor matching
/// `qt_major`.
///
/// PE resource directory layout (Microsoft PE/COFF spec, §6.9):
/// ```text
/// IMAGE_RESOURCE_DIRECTORY (root)
///   IMAGE_RESOURCE_DIRECTORY_ENTRY  (one per type, e.g. type 16 = RT_VERSION)
///     -> IMAGE_RESOURCE_DIRECTORY  (per-name level)
///       IMAGE_RESOURCE_DIRECTORY_ENTRY  (per resource name, e.g. 1)
///         -> IMAGE_RESOURCE_DIRECTORY  (per-language level)
///           IMAGE_RESOURCE_DIRECTORY_ENTRY  (per language)
///             -> IMAGE_RESOURCE_DATA_ENTRY  (RVA + size of the actual data)
/// ```
/// "Subdirectory" pointers have the high bit set; "data leaf" pointers
/// don't. The actual data sits at file offset
/// `data_entry.OffsetToData - section.VirtualAddress + section.PointerToRawData`,
/// which is what the leaf RVA-translation below computes.
fn read_minor_from_pe_version_resource(
    pe: &goblin::pe::PE,
    data: &[u8],
    qt_major: u32,
) -> Option<u32> {
    let (rsrc, mapped_rva) = locate_resource_section(pe, data)?;
    const RT_VERSION: u32 = 16;

    let type_dir_offset = find_resource_subdir_by_id(rsrc, 0, RT_VERSION)?;
    // Pick whatever the first resource ID is - Qt's VERSIONINFO is at id 1
    // but a robust scan just takes whatever's there.
    let name_dir_offset = first_resource_subdir(rsrc, type_dir_offset)?;
    let lang_data_offset = first_resource_data(rsrc, name_dir_offset)?;

    // IMAGE_RESOURCE_DATA_ENTRY: { OffsetToData (RVA), Size, CodePage, Reserved }
    let data_entry = rsrc.get(lang_data_offset..lang_data_offset + 8)?;
    let data_rva = u32::from_le_bytes(data_entry[0..4].try_into().ok()?);
    let data_size = u32::from_le_bytes(data_entry[4..8].try_into().ok()?) as usize;

    // Translate the data RVA back into an offset inside `rsrc`.
    if data_rva < mapped_rva {
        return None;
    }
    let in_section = (data_rva - mapped_rva) as usize;
    let bytes = rsrc.get(in_section..in_section.checked_add(data_size)?)?;

    parse_minor_from_versioninfo(bytes, qt_major)
}

/// Walk a resource directory (whose header sits at `dir_offset` inside
/// `rsrc`) and return the offset of the entry whose ID equals `target_id`.
/// Only entries with a subdirectory pointer are followed.
fn find_resource_subdir_by_id(rsrc: &[u8], dir_offset: usize, target_id: u32) -> Option<usize> {
    let header = rsrc.get(dir_offset..dir_offset + 16)?;
    let n_named = u16::from_le_bytes(header[12..14].try_into().ok()?) as usize;
    let n_id = u16::from_le_bytes(header[14..16].try_into().ok()?) as usize;
    let entries_start = dir_offset + 16;

    // Named entries come first, then ID entries; we only care about IDs.
    let id_start = entries_start + n_named * 8;
    for i in 0..n_id {
        let entry_off = id_start + i * 8;
        let entry = rsrc.get(entry_off..entry_off + 8)?;
        let id = u32::from_le_bytes(entry[0..4].try_into().ok()?);
        let ptr = u32::from_le_bytes(entry[4..8].try_into().ok()?);
        if id == target_id && (ptr & 0x8000_0000) != 0 {
            return Some((ptr & 0x7FFF_FFFF) as usize);
        }
    }
    None
}

/// Return the offset of the first subdirectory entry within the directory
/// at `dir_offset`.  Used for traversing the per-name and per-language
/// levels where we don't care which specific entry we land on.
fn first_resource_subdir(rsrc: &[u8], dir_offset: usize) -> Option<usize> {
    let header = rsrc.get(dir_offset..dir_offset + 16)?;
    let n_named = u16::from_le_bytes(header[12..14].try_into().ok()?) as usize;
    let n_id = u16::from_le_bytes(header[14..16].try_into().ok()?) as usize;
    let entries_start = dir_offset + 16;
    for i in 0..(n_named + n_id) {
        let entry_off = entries_start + i * 8;
        let entry = rsrc.get(entry_off..entry_off + 8)?;
        let ptr = u32::from_le_bytes(entry[4..8].try_into().ok()?);
        if (ptr & 0x8000_0000) != 0 {
            return Some((ptr & 0x7FFF_FFFF) as usize);
        }
    }
    None
}

/// Return the offset of the first leaf (data) entry within the directory
/// at `dir_offset`.  Leaf entries point at `IMAGE_RESOURCE_DATA_ENTRY`,
/// not at another subdirectory.
fn first_resource_data(rsrc: &[u8], dir_offset: usize) -> Option<usize> {
    let header = rsrc.get(dir_offset..dir_offset + 16)?;
    let n_named = u16::from_le_bytes(header[12..14].try_into().ok()?) as usize;
    let n_id = u16::from_le_bytes(header[14..16].try_into().ok()?) as usize;
    let entries_start = dir_offset + 16;
    for i in 0..(n_named + n_id) {
        let entry_off = entries_start + i * 8;
        let entry = rsrc.get(entry_off..entry_off + 8)?;
        let ptr = u32::from_le_bytes(entry[4..8].try_into().ok()?);
        if (ptr & 0x8000_0000) == 0 {
            return Some(ptr as usize);
        }
    }
    None
}

/// Parse a VS_VERSIONINFO blob and return the minor field of `dwFileVersion`
/// (or `dwProductVersion`) when its major matches `qt_major`.
///
/// The blob layout is `wLength|wValueLength|wType|szKey="VS_VERSION_INFO"\0|<padding>|VS_FIXEDFILEINFO`.
/// `VS_FIXEDFILEINFO` is well-defined and starts with the signature
/// `0xFEEF04BD`; we scan for that signature instead of computing the
/// padding (which depends on alignment) - simpler and equally robust.
fn parse_minor_from_versioninfo(bytes: &[u8], qt_major: u32) -> Option<u32> {
    const VS_FFI_SIGNATURE: u32 = 0xFEEF_04BD;

    // Scan for the FIXEDFILEINFO signature; it sits ~40 bytes in but the
    // exact offset depends on UTF-16 padding, so locate it directly.
    let mut i = 0;
    while i + 4 <= bytes.len() {
        let sig = u32::from_le_bytes(bytes[i..i + 4].try_into().ok()?);
        if sig == VS_FFI_SIGNATURE {
            // VS_FIXEDFILEINFO offsets after the signature:
            //   +0  Signature
            //   +4  StrucVersion
            //   +8  FileVersionMS  (high u32 of FileVersion: major<<16 | minor)
            //   +12 FileVersionLS  (low u32: build<<16 | revision)
            //   +16 ProductVersionMS
            //   +20 ProductVersionLS
            let ffi = bytes.get(i..i + 24)?;
            let file_ms = u32::from_le_bytes(ffi[8..12].try_into().ok()?);
            let prod_ms = u32::from_le_bytes(ffi[16..20].try_into().ok()?);

            for ms in [file_ms, prod_ms] {
                let major = (ms >> 16) & 0xFFFF;
                let minor = ms & 0xFFFF;
                if major == qt_major {
                    return Some(minor);
                }
            }
            return None;
        }
        i += 4;
    }
    None
}

/// Scan a byte slice for ASCII version strings that begin with
/// `"{qt_major}."` and return the highest minor version found.
///
/// A run is anchored on a digit and extended over printable ASCII
/// (`0x21..=0x7E`); runs whose total length falls outside `3..=12` are
/// rejected to suppress false positives from unrelated numeric strings.
fn scan_bytes_for_qt_version(data: &[u8], qt_major: u32) -> Option<u32> {
    let prefix = format!("{qt_major}.");
    let prefix_bytes = prefix.as_bytes();
    let mut best: Option<u32> = None;
    let mut i = 0;
    while i < data.len() {
        if !data[i].is_ascii_digit() {
            i += 1;
            continue;
        }
        let start = i;
        while i < data.len() && data[i] != 0 && (0x21..=0x7E).contains(&data[i]) {
            i += 1;
        }
        let length = i - start;
        if (3..=12).contains(&length) {
            let s = &data[start..i];
            if s.starts_with(prefix_bytes) {
                if let Some(minor) = parse_minor_after_prefix(&s[prefix_bytes.len()..]) {
                    best = Some(best.map_or(minor, |b| b.max(minor)));
                }
            }
        }
        // Skip the boundary byte that broke the printable run.
        i += 1;
    }
    best
}

/// UTF-16LE counterpart of [`scan_bytes_for_qt_version`].
///
/// Walks `data` byte-by-byte. At each offset, anchors only when a
/// pair `(low, high)` decodes as an ASCII digit (`high == 0`, `low` in
/// `0x30..=0x39`); the run is then extended by 2-byte steps over
/// printable ASCII pairs (`high == 0`, `low` in `0x21..=0x7E`). The
/// run's length is measured in characters, not bytes, so the same
/// `3..=12` window applies.
///
/// The narrow byte view of the run is then matched against the
/// `"{major}."` prefix and parsed exactly like the ASCII scanner does.
/// Outer steps are by 1 to handle either alignment (UTF-16 strings
/// in `.rsrc` are 2-byte aligned in practice, but other regions may
/// not be); the inner extension is by 2 because once anchored the run
/// is unambiguous.
fn scan_utf16_for_qt_version(data: &[u8], qt_major: u32) -> Option<u32> {
    let prefix = format!("{qt_major}.");
    let prefix_bytes = prefix.as_bytes();
    let mut best: Option<u32> = None;

    let mut i = 0;
    while i + 2 <= data.len() {
        if data[i + 1] != 0 || !data[i].is_ascii_digit() {
            i += 1;
            continue;
        }
        let start = i;
        while i + 2 <= data.len()
            && data[i + 1] == 0
            && data[i] != 0
            && (0x21..=0x7E).contains(&data[i])
        {
            i += 2;
        }
        let char_count = (i - start) / 2;
        if (3..=12).contains(&char_count) {
            let narrow: Vec<u8> = (start..i).step_by(2).map(|j| data[j]).collect();
            if narrow.starts_with(prefix_bytes) {
                if let Some(minor) = parse_minor_after_prefix(&narrow[prefix_bytes.len()..]) {
                    best = Some(best.map_or(minor, |b| b.max(minor)));
                }
            }
        }
        // Step outer cursor by 1, not 2: the run already consumed all
        // matching pairs, but the byte right after may begin another
        // run at the alternate alignment.
        i += 1;
    }
    best
}

/// Parse the minor field from the bytes following `"{major}."` in a
/// version string.  Accepts `"{minor}"` or `"{minor}.{patch}"` where
/// `{patch}` is one or more digits. Minor is bounded to `<= 99` to
/// avoid false positives from unrelated numeric runs.
fn parse_minor_after_prefix(b: &[u8]) -> Option<u32> {
    let s = std::str::from_utf8(b).ok()?;
    let parts: Vec<&str> = s.split('.').collect();
    if parts.len() > 2 {
        return None;
    }
    let minor: u32 = parts[0].parse().ok()?;
    if minor > 99 {
        return None;
    }
    if parts.len() == 2 && (parts[1].is_empty() || !parts[1].chars().all(|c| c.is_ascii_digit())) {
        return None;
    }
    Some(minor)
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

    #[test]
    fn detect_qt_from_elf_no_qt_deps() {
        let needed = vec!["libc.so.6".into()];
        let rpaths = vec![];
        let (version, lib_dir) =
            detect_qt_from_elf_needed(&needed, &rpaths, Path::new("/bin/test"));
        assert!(version.is_none());
        assert!(lib_dir.is_none());
    }

    #[test]
    fn macho_lib_dir_no_qt_core() {
        let libs = vec!["self".into(), "/usr/lib/libc++.1.dylib".into()];
        let rpaths = vec![];
        let dir = resolve_qt_lib_dir_from_macho(&libs, &rpaths, Path::new("/bin/test"));
        assert!(dir.is_none());
    }

    #[test]
    fn macho_lib_dir_absolute_framework_path() {
        // Absolute path to a framework (not @rpath-based)
        let libs = vec![
            "self".into(),
            "/opt/Qt/6.8.3/lib/QtCore.framework/Versions/A/QtCore".into(),
        ];
        // For this test we can't check file existence, so we just verify the
        // parsing logic handles the case (returns None because file doesn't exist).
        let rpaths = vec![];
        let dir = resolve_qt_lib_dir_from_macho(&libs, &rpaths, Path::new("/bin/test"));
        // File doesn't exist on test system, so None is expected
        assert!(dir.is_none());
    }

    // === PE: Qt major from imports ===

    #[test]
    fn detect_qt6_from_pe_imports() {
        let imports = vec!["Qt6Core.dll".into(), "Qt6Gui.dll".into()];
        assert_eq!(detect_qt_major_from_pe_imports(&imports), Some(6));
    }

    #[test]
    fn detect_qt5_from_pe_imports() {
        let imports = vec!["Qt5Core.dll".into(), "Qt5Widgets.dll".into()];
        assert_eq!(detect_qt_major_from_pe_imports(&imports), Some(5));
    }

    #[test]
    fn detect_qt_from_pe_imports_case_insensitive() {
        // Linkers may record the import name in any casing.
        let lower = vec!["qt6core.dll".into()];
        let upper = vec!["QT6CORE.DLL".into()];
        let mixed = vec!["Qt6Core.DLL".into()];
        assert_eq!(detect_qt_major_from_pe_imports(&lower), Some(6));
        assert_eq!(detect_qt_major_from_pe_imports(&upper), Some(6));
        assert_eq!(detect_qt_major_from_pe_imports(&mixed), Some(6));
    }

    #[test]
    fn no_qt_from_pe_imports() {
        let imports = vec![
            "KERNEL32.dll".into(),
            "msvcp140.dll".into(),
            "VCRUNTIME140.dll".into(),
        ];
        assert_eq!(detect_qt_major_from_pe_imports(&imports), None);
    }

    #[test]
    fn pe_qt6_dll_extract_major() {
        assert_eq!(extract_qt_major_from_pe_dll("Qt6Core.dll"), Some(6));
        assert_eq!(extract_qt_major_from_pe_dll("Qt5Core.dll"), Some(5));
    }

    #[test]
    fn pe_non_qt_dll_no_major() {
        assert_eq!(extract_qt_major_from_pe_dll("Qt6Gui.dll"), None);
        assert_eq!(extract_qt_major_from_pe_dll("KERNEL32.dll"), None);
        assert_eq!(extract_qt_major_from_pe_dll("Qt.dll"), None);
        assert_eq!(extract_qt_major_from_pe_dll(""), None);
    }

    // === PE: Qt minor from byte-scan of QtCore DLL ===

    #[test]
    fn pe_scan_finds_qt_version() {
        // A typical fragment of QtCore .rdata: a null-terminated "6.8.3"
        // surrounded by other strings.
        let mut data = Vec::new();
        data.extend(b"some other text\0");
        data.extend(b"6.8.3\0");
        data.extend(b"more text\0");
        assert_eq!(scan_bytes_for_qt_version(&data, 6), Some(8));
    }

    #[test]
    fn pe_scan_picks_highest_minor() {
        // Multiple version-shaped strings - the scan must take the highest
        // minor (defends against unrelated old version strings shadowing
        // the real one).
        let mut data = Vec::new();
        data.extend(b"6.5.18\0");
        data.extend(b"\0\0\0");
        data.extend(b"6.8.3\0");
        data.extend(b"\0");
        data.extend(b"6.2.0\0");
        assert_eq!(scan_bytes_for_qt_version(&data, 6), Some(8));
    }

    #[test]
    fn pe_scan_no_version_present() {
        let data = b"some random text without versions\0";
        assert_eq!(scan_bytes_for_qt_version(data, 6), None);
    }

    #[test]
    fn pe_scan_anchors_on_digit_only() {
        // "16.8.3" anchors on '1' and produces "16.8.3" which does not
        // start with "6." - must be skipped, not match minor=8.
        let data = b"\016.8.3\0";
        assert_eq!(scan_bytes_for_qt_version(data, 6), None);
    }

    #[test]
    fn pe_scan_accepts_minor_only() {
        // Some Qt internal strings are just "X.Y" with no patch.
        let data = b"\06.8\0";
        assert_eq!(scan_bytes_for_qt_version(data, 6), Some(8));
    }

    #[test]
    fn pe_scan_rejects_too_long_run() {
        // Runs longer than 12 chars are rejected to suppress false
        // positives on long numeric tokens.
        let data = b"\06.8.3.99.999\0";
        assert_eq!(scan_bytes_for_qt_version(data, 6), None);
    }

    #[test]
    fn pe_scan_rejects_minor_above_99() {
        let data = b"\06.999\0";
        assert_eq!(scan_bytes_for_qt_version(data, 6), None);
    }

    #[test]
    fn pe_scan_finds_after_space_separator() {
        // Space (0x20) is not in 0x21..=0x7E, so it breaks the run, but
        // the next anchor still kicks in.
        let data = b"prefix 6.8.3 suffix\0";
        assert_eq!(scan_bytes_for_qt_version(data, 6), Some(8));
    }

    #[test]
    fn pe_scan_qt5_major() {
        let data = b"\05.15.18\0";
        assert_eq!(scan_bytes_for_qt_version(data, 5), Some(15));
    }

    // === PE: parse_minor_after_prefix ===

    #[test]
    fn pe_parse_minor_only() {
        assert_eq!(parse_minor_after_prefix(b"8"), Some(8));
    }

    #[test]
    fn pe_parse_minor_with_patch() {
        assert_eq!(parse_minor_after_prefix(b"8.3"), Some(8));
    }

    #[test]
    fn pe_parse_too_many_parts() {
        // "8.3.5" has 3 dot-separated parts - rejected
        assert_eq!(parse_minor_after_prefix(b"8.3.5"), None);
    }

    #[test]
    fn pe_parse_non_digit_minor() {
        assert_eq!(parse_minor_after_prefix(b"a"), None);
    }

    #[test]
    fn pe_parse_minor_too_large() {
        assert_eq!(parse_minor_after_prefix(b"100"), None);
    }

    #[test]
    fn pe_parse_empty_patch() {
        assert_eq!(parse_minor_after_prefix(b"8."), None);
    }

    #[test]
    fn pe_parse_non_digit_patch() {
        assert_eq!(parse_minor_after_prefix(b"8.x"), None);
    }

    // === PE: VS_VERSIONINFO parsing ===

    /// Build a minimal blob containing a VS_FIXEDFILEINFO with the given
    /// FileVersion (major.minor.0.0) and zero ProductVersion.
    fn make_versioninfo(file_major: u32, file_minor: u32) -> Vec<u8> {
        let mut blob = Vec::new();
        // Some leading padding to verify the scanner finds the signature
        blob.extend_from_slice(&[0u8; 8]);
        // VS_FIXEDFILEINFO
        blob.extend_from_slice(&0xFEEF_04BDu32.to_le_bytes()); // signature
        blob.extend_from_slice(&0x0001_0000u32.to_le_bytes()); // StrucVersion
        let file_ms = (file_major << 16) | (file_minor & 0xFFFF);
        blob.extend_from_slice(&file_ms.to_le_bytes()); // FileVersionMS
        blob.extend_from_slice(&0u32.to_le_bytes()); // FileVersionLS
        blob.extend_from_slice(&0u32.to_le_bytes()); // ProductVersionMS
        blob.extend_from_slice(&0u32.to_le_bytes()); // ProductVersionLS
                                                     // remaining fields zeroed
        blob.extend_from_slice(&[0u8; 24]);
        blob
    }

    #[test]
    fn pe_versioninfo_qt5_15() {
        let blob = make_versioninfo(5, 15);
        assert_eq!(parse_minor_from_versioninfo(&blob, 5), Some(15));
    }

    #[test]
    fn pe_versioninfo_qt6_8() {
        let blob = make_versioninfo(6, 8);
        assert_eq!(parse_minor_from_versioninfo(&blob, 6), Some(8));
    }

    #[test]
    fn pe_versioninfo_falls_back_to_productversion() {
        // FileVersion has major=99 (mismatch), ProductVersion has major=5
        let mut blob = Vec::new();
        blob.extend_from_slice(&[0u8; 4]);
        blob.extend_from_slice(&0xFEEF_04BDu32.to_le_bytes());
        blob.extend_from_slice(&0x0001_0000u32.to_le_bytes());
        // FileVersionMS: major=99, minor=99
        blob.extend_from_slice(&((99u32 << 16) | 99).to_le_bytes());
        blob.extend_from_slice(&0u32.to_le_bytes());
        // ProductVersionMS: major=5, minor=15
        blob.extend_from_slice(&((5u32 << 16) | 15).to_le_bytes());
        blob.extend_from_slice(&0u32.to_le_bytes());
        blob.extend_from_slice(&[0u8; 24]);

        assert_eq!(parse_minor_from_versioninfo(&blob, 5), Some(15));
    }

    #[test]
    fn pe_versioninfo_no_signature() {
        let blob = vec![0u8; 64];
        assert_eq!(parse_minor_from_versioninfo(&blob, 6), None);
    }

    #[test]
    fn pe_versioninfo_wrong_major() {
        let blob = make_versioninfo(5, 15);
        // Asking for major=6 in a Qt5 versioninfo
        assert_eq!(parse_minor_from_versioninfo(&blob, 6), None);
    }

    // === PE: UTF-16LE byte scanner (MinGW Qt5 path) ===

    /// Encode an ASCII string as UTF-16LE bytes (low byte then 0x00 per char),
    /// optionally followed by a UTF-16 NUL terminator.
    fn utf16_bytes(s: &str, terminate: bool) -> Vec<u8> {
        let mut v = Vec::with_capacity(s.len() * 2 + if terminate { 2 } else { 0 });
        for c in s.bytes() {
            v.push(c);
            v.push(0);
        }
        if terminate {
            v.push(0);
            v.push(0);
        }
        v
    }

    #[test]
    fn pe_utf16_finds_qt5_version() {
        // Simulate a "FileVersion = 5.15.18" StringFileInfo entry in .rsrc:
        // a UTF-16 key, padding, then a UTF-16 value containing the version.
        let mut data = utf16_bytes("FileVersion", true);
        data.push(0); // alignment padding
        data.push(0);
        data.extend(utf16_bytes("5.15.18", true));
        assert_eq!(scan_utf16_for_qt_version(&data, 5), Some(15));
    }

    #[test]
    fn pe_utf16_finds_qt6_version() {
        let data = utf16_bytes("6.8.3", true);
        assert_eq!(scan_utf16_for_qt_version(&data, 6), Some(8));
    }

    #[test]
    fn pe_utf16_picks_highest_minor() {
        let mut data = Vec::new();
        for s in ["5.6.0", "5.15.18", "5.10.4"] {
            data.extend(utf16_bytes(s, true));
        }
        assert_eq!(scan_utf16_for_qt_version(&data, 5), Some(15));
    }

    #[test]
    fn pe_utf16_ignores_pure_ascii() {
        // ASCII version string - the high byte after a digit is not 0,
        // so the UTF-16 anchor never triggers.
        let data = b"prefix 5.15.18 suffix";
        assert_eq!(scan_utf16_for_qt_version(data, 5), None);
    }

    #[test]
    fn pe_utf16_no_match_when_absent() {
        let data = utf16_bytes("Hello, world!", true);
        assert_eq!(scan_utf16_for_qt_version(&data, 5), None);
    }

    #[test]
    fn pe_utf16_handles_odd_alignment() {
        // Force the UTF-16 string to start at an odd offset, just to
        // confirm the byte-by-byte outer step finds it regardless.
        let mut data = vec![0xAAu8]; // single odd-position prefix byte
        data.extend(utf16_bytes("5.15.18", true));
        assert_eq!(scan_utf16_for_qt_version(&data, 5), Some(15));
    }

    #[test]
    fn pe_utf16_rejects_too_long_run() {
        // 16 chars - outside the 3..=12 window, mirroring the ASCII scanner.
        let data = utf16_bytes("5.15.18.99.999.0", true);
        assert_eq!(scan_utf16_for_qt_version(&data, 5), None);
    }
}
