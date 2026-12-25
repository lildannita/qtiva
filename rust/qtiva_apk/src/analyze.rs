use goblin::elf::Elf;
use log::debug;
use std::{
    fs::File,
    io::{Read, Seek},
    ops::Range,
    path::Path,
    str,
};
use zip::ZipArchive;

use crate::error::ApkError;
use qtiva_common::{Arch, QtVersion, QTIVA_AGENT_LIB_FOR_ANDROID};

/// Result of analyzing an APK.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ApkInfo {
    /// The analyzed ABI: the agent goes to `lib/{abi}/`.
    abi: Arch,
    qt_version: QtVersion,
    /// Qt `.so` libraries present in `lib/{abi}/` (filenames only).
    qt_libs: Vec<String>,
    /// Non-Qt, non-system application `.so` libraries (filenames only).
    app_libs: Vec<String>,
}

impl ApkInfo {
    /// Analyze an APK file: detect ABIs, Qt version, library inventory.
    pub fn analyze(apk_path: &Path, abi_hint: Option<Arch>) -> Result<Self, ApkError> {
        if apk_path.as_os_str().is_empty() {
            return Err(ApkError::EmptyPath);
        }
        if !apk_path.is_file() {
            return Err(ApkError::ApkNotFound(apk_path.into()));
        }

        debug!("Analyzing APK: {}", apk_path.display());

        let file = File::open(apk_path).map_err(|e| ApkError::Io {
            path: apk_path.into(),
            source: e,
        })?;
        let mut archive = ZipArchive::new(file).map_err(|e| ApkError::ZipError {
            path: apk_path.into(),
            source: e,
        })?;

        let abis = discover_abis(&mut archive);
        if abis.is_empty() {
            return Err(ApkError::NoNativeLibs(apk_path.into()));
        }
        debug!("  ABIs found: {:?}", abis);

        let abi = select_abi(&abis, abi_hint)?;

        let (qt_libs, app_libs) = categorize_libs(&mut archive, abi);
        debug!("  Qt libs: {:?}", qt_libs);
        debug!("  App libs: {:?}", app_libs);

        if app_libs.is_empty() {
            return Err(ApkError::NoAppLib {
                abi: abi.as_ref().into(),
            });
        }

        let qt_major = detect_qt_major_from_filenames(&qt_libs)
            .ok_or_else(|| ApkError::NoQtDependency(apk_path.into()))?;
        debug!("  Qt major: {}", qt_major);

        let core_filename = find_qt_core_filename(&qt_libs, qt_major, abi);
        let qt_minor = match core_filename {
            Some(ref name) => {
                let entry_path = format!("lib/{}/{name}", abi.as_ref());
                detect_qt_minor_from_elf(&mut archive, &entry_path, qt_major, apk_path)?
            }
            None => {
                return Err(ApkError::QtMinorNotDetected(apk_path.into()));
            }
        };
        debug!("  Qt minor: {}", qt_minor);

        Ok(Self {
            abi,
            qt_version: QtVersion::new(qt_major, qt_minor),
            qt_libs,
            app_libs,
        })
    }

    #[inline]
    pub fn abi(&self) -> Arch {
        self.abi
    }
    #[inline]
    pub fn qt_version(&self) -> &QtVersion {
        &self.qt_version
    }
    #[inline]
    pub fn qt_libs(&self) -> &[String] {
        &self.qt_libs
    }
    #[inline]
    pub fn app_libs(&self) -> &[String] {
        &self.app_libs
    }
}

// ==========================================================================
// ABI discovery
// ==========================================================================

/// Scan ZIP entries to find unique `lib/{abi}/` directories.
fn discover_abis<R: Read + Seek>(archive: &mut ZipArchive<R>) -> Vec<Arch> {
    let mut abis = Vec::new();
    for i in 0..archive.len() {
        let Ok(entry) = archive.by_index_raw(i) else {
            continue;
        };
        let Ok(name) = entry.name() else {
            continue;
        };
        if let Some(abi) = extract_abi_from_path(&name) {
            if !abis.contains(&abi) {
                abis.push(abi);
            }
        }
    }
    abis.sort_by_key(|a| a.as_ref().to_string());
    abis
}

/// The ABI to work with: `hint` if the APK has it, else the only one of the APK.
fn select_abi(abis: &[Arch], hint: Option<Arch>) -> Result<Arch, ApkError> {
    let names = || abis.iter().map(|a| a.as_ref().to_string()).collect();
    match (hint, abis) {
        (Some(hint), _) if abis.contains(&hint) => Ok(hint),
        (Some(hint), _) => Err(ApkError::AbiNotFound {
            abi: hint.as_ref().into(),
            abis: names(),
        }),
        (None, [abi]) => Ok(*abi),
        (None, _) => Err(ApkError::MultipleAbis { abis: names() }),
    }
}

/// Extract ABI from a path like `lib/arm64-v8a/libFoo.so`.
fn extract_abi_from_path(path: &str) -> Option<Arch> {
    let rest = path.strip_prefix("lib/")?;
    let slash = rest.find('/')?;
    let abi = &rest[..slash];
    // Only consider entries that are actual .so files (not just the directory)
    let after_abi = &rest[slash + 1..];
    if after_abi.ends_with(".so") && !after_abi.contains('/') {
        Arch::from_android_abi(abi)
    } else {
        None
    }
}

// ==========================================================================
// Library categorization
// ==========================================================================

/// Ignored library filenames.
const IGNORED_LIBS: &[&str] = &["libc++_shared.so", QTIVA_AGENT_LIB_FOR_ANDROID];

/// Categorize `.so` files in `lib/{abi}/` into (qt_libs, app_libs).
/// Returns filenames only (not full paths).
fn categorize_libs<R: Read + Seek>(
    archive: &mut ZipArchive<R>,
    abi: Arch,
) -> (Vec<String>, Vec<String>) {
    assert!(abi.is_android());
    let prefix = format!("lib/{}/", abi.as_ref());
    let mut qt_libs = Vec::new();
    let mut app_libs = Vec::new();

    for i in 0..archive.len() {
        let Ok(entry) = archive.by_index_raw(i) else {
            continue;
        };
        let Ok(name) = entry.name() else {
            continue;
        };
        let Some(filename) = name.strip_prefix(&prefix) else {
            continue;
        };
        if !filename.ends_with(".so") || filename.contains('/') {
            continue;
        }
        if IGNORED_LIBS.contains(&filename) {
            continue;
        }
        if is_qt_lib(filename) {
            qt_libs.push(filename.to_string());
        } else {
            app_libs.push(filename.to_string());
        }
    }

    qt_libs.sort();
    app_libs.sort();
    (qt_libs, app_libs)
}

/// Check if a filename looks like a Qt library: `libQt5*` or `libQt6*`.
fn is_qt_lib(filename: &str) -> bool {
    if let Some(rest) = filename.strip_prefix("libQt") {
        rest.starts_with(|c: char| c.is_ascii_digit())
    } else {
        false
    }
}

// ==========================================================================
// Qt version detection
// ==========================================================================

/// Detect Qt major version from library filenames.
fn detect_qt_major_from_filenames(qt_libs: &[String]) -> Option<u32> {
    for lib in qt_libs {
        // Looks for `libQt{N}Core` pattern.
        if let Some(rest) = lib.strip_prefix("libQt") {
            let ch = rest.chars().next()?;
            if ch.is_ascii_digit() && rest[1..].starts_with("Core") {
                return ch.to_digit(10);
            }
        }
    }
    None
}

/// Find the QtCore library filename for the given major version and ABI.
fn find_qt_core_filename(qt_libs: &[String], qt_major: u32, abi: Arch) -> Option<String> {
    let expected = format!("libQt{qt_major}Core_{}.so", abi.as_ref());
    qt_libs.iter().find(|s| **s == expected).cloned()
}

/// Detect Qt minor version by analyzing the ELF content of the QtCore library.
fn detect_qt_minor_from_elf<R: Read + Seek>(
    archive: &mut ZipArchive<R>,
    entry_path: &str,
    qt_major: u32,
    apk_path: &Path,
) -> Result<u32, ApkError> {
    let data = read_zip_entry(archive, entry_path)?;

    let elf = Elf::parse(&data).map_err(|e| ApkError::ElfParseFailed {
        entry: entry_path.into(),
        reason: e.to_string(),
    })?;

    // Qt6: qt_version_tag symbols
    if qt_major == 6 {
        if let Some(minor) = detect_minor_from_version_tag_symbols(&elf, qt_major) {
            debug!("  Qt minor detected from qt_version_tag symbol: {}", minor);
            return Ok(minor);
        }
    }

    // Qt5, Qt6-fallback: scan raw bytes for version string
    if let Some(minor) = detect_minor_from_rodata(&elf, &data, qt_major) {
        debug!("  Qt minor detected from .rodata version string: {}", minor);
        return Ok(minor);
    }

    Err(ApkError::QtMinorNotDetected(apk_path.into()))
}

/// Read a ZIP entry into a byte vector.
fn read_zip_entry<R: Read + Seek>(
    archive: &mut ZipArchive<R>,
    entry_path: &str,
) -> Result<Vec<u8>, ApkError> {
    let mut entry = archive
        .by_name(entry_path)
        .map_err(|e| ApkError::ZipError {
            path: entry_path.into(),
            source: e,
        })?;
    let mut buf = Vec::with_capacity(entry.size() as usize);
    entry.read_to_end(&mut buf).map_err(|e| ApkError::Io {
        path: entry_path.into(),
        source: e,
    })?;
    Ok(buf)
}

/// Qt6 stores version tag symbols like `qt_version_tag_6_8` in `.dynsym`.
/// We scan all dynamic symbols and pick the one matching the Qt major.
fn detect_minor_from_version_tag_symbols(elf: &Elf, qt_major: u32) -> Option<u32> {
    let prefix = format!("qt_version_tag_{qt_major}_");
    let mut best_minor: Option<u32> = None;

    for sym in &elf.dynsyms {
        if let Some(name) = elf.dynstrtab.get_at(sym.st_name) {
            if let Some(rest) = name.strip_prefix(&prefix) {
                if let Ok(minor) = rest.parse::<u32>() {
                    best_minor = Some(match best_minor {
                        Some(cur) if cur >= minor => cur,
                        _ => minor,
                    });
                }
            }
        }
    }

    best_minor
}

/// Qt5 (and fallback for Qt6): scan `.rodata` section for a null-terminated
/// string matching `"{major}.{minor}.{patch}"`.
///
/// We look specifically in `.rodata` to reduce false positives.
/// If `.rodata` is not found, fall back to scanning the full ELF data.
fn detect_minor_from_rodata(elf: &Elf, data: &[u8], qt_major: u32) -> Option<u32> {
    // Try to find .rodata section
    let range = find_rodata_range(elf).unwrap_or(0..data.len());
    let slice = &data[range];

    scan_bytes_for_qt_version(slice, qt_major)
}

/// Find the byte range of the `.rodata` section.
fn find_rodata_range(elf: &Elf) -> Option<Range<usize>> {
    for sh in &elf.section_headers {
        if let Some(name) = elf.shdr_strtab.get_at(sh.sh_name) {
            if name == ".rodata" {
                let start = sh.sh_offset as usize;
                let end = start + sh.sh_size as usize;
                return Some(start..end);
            }
        }
    }
    None
}

/// Scan raw bytes for a null-terminated string matching `"{major}.{minor}.{patch}"`.
fn scan_bytes_for_qt_version(data: &[u8], qt_major: u32) -> Option<u32> {
    let major_prefix = format!("{}.", qt_major);
    let mut best_minor: Option<u32> = None;

    // Scan for null-terminated strings that look like "M.N.P"
    let mut i = 0;
    while i < data.len() {
        // Find start of a potential version string
        if !data[i].is_ascii_digit() {
            i += 1;
            continue;
        }

        // Read until null terminator or non-printable byte
        let start = i;
        while i < data.len() && data[i] != 0 && data[i].is_ascii_graphic() {
            i += 1;
        }
        let end = i;
        let len = end - start;

        // Version strings are short: "5.15.18" = 7 chars, max reasonable is ~10
        if len >= 3 && len <= 12 {
            if let Ok(s) = str::from_utf8(&data[start..end]) {
                if let Some(rest) = s.strip_prefix(&major_prefix) {
                    // We collect all matches and pick the one with the highest minor,
                    // as the Qt version string in QtCore is the canonical one
                    if let Some(minor) = parse_minor_patch(rest) {
                        best_minor = Some(match best_minor {
                            Some(cur) if cur >= minor => cur,
                            _ => minor,
                        });
                    }
                }
            }
        }

        i += 1;
    }

    best_minor
}

/// Parse `"minor.patch"` or `"minor"` from a string, returning the minor part.
fn parse_minor_patch(s: &str) -> Option<u32> {
    let minor_str = s.split('.').next()?;
    let minor = minor_str.parse::<u32>().ok()?;
    // Sanity check: minor should be reasonable
    if minor > 99 {
        return None;
    }
    // Verify the rest is either empty or ".patch" (digits)
    if let Some(rest) = s.strip_prefix(minor_str) {
        if rest.is_empty() {
            return Some(minor);
        }
        if let Some(patch_str) = rest.strip_prefix('.') {
            if patch_str.chars().all(|c| c.is_ascii_digit()) && !patch_str.is_empty() {
                return Some(minor);
            }
        }
        // Anything else (e.g. "15abc") is not a version
        return None;
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    // === ABI selection ===

    #[test]
    fn select_abi_takes_the_hint() {
        let abis = [Arch::Arm64V8a, Arch::X86_64];
        assert_eq!(select_abi(&abis, Some(Arch::X86_64)).unwrap(), Arch::X86_64);
        assert_eq!(
            select_abi(&abis, Some(Arch::Arm64V8a)).unwrap(),
            Arch::Arm64V8a
        );
    }

    #[test]
    fn select_abi_without_hint() {
        assert_eq!(select_abi(&[Arch::X86_64], None).unwrap(), Arch::X86_64);

        let err = select_abi(&[Arch::Arm64V8a, Arch::X86_64], None).unwrap_err();
        assert!(matches!(err, ApkError::MultipleAbis { .. }), "got: {err:?}");
    }

    #[test]
    fn select_abi_hint_not_in_apk() {
        let err = select_abi(&[Arch::Arm64V8a], Some(Arch::X86_64)).unwrap_err();
        assert!(matches!(err, ApkError::AbiNotFound { .. }), "got: {err:?}");
    }

    // === ABI extraction ===

    #[test]
    fn extract_abi_arm64() {
        assert_eq!(
            extract_abi_from_path("lib/arm64-v8a/libQt6Core_arm64-v8a.so"),
            Some(Arch::Arm64V8a)
        );
    }

    #[test]
    fn extract_abi_x86_64() {
        assert_eq!(
            extract_abi_from_path("lib/x86_64/libQt5Core_x86_64.so"),
            Some(Arch::X86_64)
        );
    }

    #[test]
    fn extract_abi_desktop_arm64_rejected() {
        // "arm64" is not a valid Android ABI
        assert_eq!(extract_abi_from_path("lib/arm64/libFoo.so"), None);
    }

    #[test]
    fn extract_abi_not_so() {
        assert_eq!(extract_abi_from_path("lib/arm64-v8a/somefile.txt"), None);
    }

    #[test]
    fn extract_abi_nested() {
        assert_eq!(extract_abi_from_path("lib/arm64-v8a/sub/libFoo.so"), None);
    }

    #[test]
    fn extract_abi_no_lib_prefix() {
        assert_eq!(extract_abi_from_path("assets/arm64-v8a/libFoo.so"), None);
    }

    // === Library categorization ===

    #[test]
    fn is_qt_lib_positive() {
        assert!(is_qt_lib("libQt6Core_arm64-v8a.so"));
        assert!(is_qt_lib("libQt5Gui_x86_64.so"));
        assert!(is_qt_lib("libQt6Widgets_arm64-v8a.so"));
    }

    #[test]
    fn is_qt_lib_negative() {
        assert!(!is_qt_lib("libc++_shared.so"));
        assert!(!is_qt_lib("libmyapp.so"));
        assert!(!is_qt_lib(QTIVA_AGENT_LIB_FOR_ANDROID));
        assert!(!is_qt_lib("libQtAda.so"));
    }

    // === Qt major detection ===

    #[test]
    fn detect_major_qt6() {
        let libs = vec![
            "libQt6Core_arm64-v8a.so".into(),
            "libQt6Gui_arm64-v8a.so".into(),
        ];
        assert_eq!(detect_qt_major_from_filenames(&libs), Some(6));
    }

    #[test]
    fn detect_major_qt5() {
        let libs = vec![
            "libQt5Core_x86_64.so".into(),
            "libQt5Widgets_x86_64.so".into(),
        ];
        assert_eq!(detect_qt_major_from_filenames(&libs), Some(5));
    }

    #[test]
    fn detect_major_no_core() {
        let libs = vec!["libQt6Gui_arm64-v8a.so".into()];
        assert_eq!(detect_qt_major_from_filenames(&libs), None);
    }

    // === QtCore filename ===

    #[test]
    fn find_core_filename() {
        let libs = vec![
            "libQt6Core_arm64-v8a.so".into(),
            "libQt6Gui_arm64-v8a.so".into(),
        ];
        assert_eq!(
            find_qt_core_filename(&libs, 6, Arch::Arm64V8a),
            Some("libQt6Core_arm64-v8a.so".into())
        );
    }

    #[test]
    fn find_core_filename_missing() {
        let libs = vec!["libQt6Gui_arm64-v8a.so".into()];
        assert_eq!(find_qt_core_filename(&libs, 6, Arch::Arm64V8a), None);
    }

    // === Version string parsing ===

    #[test]
    fn parse_minor_patch_full() {
        assert_eq!(parse_minor_patch("15.18"), Some(15));
        assert_eq!(parse_minor_patch("8.3"), Some(8));
        assert_eq!(parse_minor_patch("5.8"), Some(5));
    }

    #[test]
    fn parse_minor_patch_minor_only() {
        assert_eq!(parse_minor_patch("15"), Some(15));
        assert_eq!(parse_minor_patch("8"), Some(8));
    }

    #[test]
    fn parse_minor_patch_invalid() {
        assert_eq!(parse_minor_patch(""), None);
        assert_eq!(parse_minor_patch("abc"), None);
        assert_eq!(parse_minor_patch("15.abc"), None);
        assert_eq!(parse_minor_patch("15."), None);
    }

    #[test]
    fn parse_minor_patch_too_large() {
        assert_eq!(parse_minor_patch("100.0"), None);
    }

    // === Byte scanning ===

    #[test]
    fn scan_finds_qt5_version() {
        // Simulate a .rodata section with a version string
        let mut data = vec![0u8; 100];
        let version = b"5.15.18";
        data[50..50 + version.len()].copy_from_slice(version);
        data[50 + version.len()] = 0; // null terminator

        assert_eq!(scan_bytes_for_qt_version(&data, 5), Some(15));
    }

    #[test]
    fn scan_finds_qt6_version() {
        let mut data = vec![0u8; 100];
        let version = b"6.8.3";
        data[30..30 + version.len()].copy_from_slice(version);
        data[30 + version.len()] = 0;

        assert_eq!(scan_bytes_for_qt_version(&data, 6), Some(8));
    }

    #[test]
    fn scan_no_match() {
        let data = vec![0u8; 100];
        assert_eq!(scan_bytes_for_qt_version(&data, 5), None);
    }

    #[test]
    fn scan_ignores_wrong_major() {
        let mut data = vec![0u8; 100];
        let version = b"6.8.3";
        data[30..30 + version.len()].copy_from_slice(version);
        data[30 + version.len()] = 0;

        // Scanning for major 5 should not match "6.8.3"
        assert_eq!(scan_bytes_for_qt_version(&data, 5), None);
    }

    #[test]
    fn scan_picks_highest_minor() {
        let mut data = vec![0u8; 200];
        // Two version strings: 6.5.8 and 6.8.3
        let v1 = b"6.5.8";
        data[30..30 + v1.len()].copy_from_slice(v1);
        data[30 + v1.len()] = 0;
        let v2 = b"6.8.3";
        data[80..80 + v2.len()].copy_from_slice(v2);
        data[80 + v2.len()] = 0;

        assert_eq!(scan_bytes_for_qt_version(&data, 6), Some(8));
    }
}
