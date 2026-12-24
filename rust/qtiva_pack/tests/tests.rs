use std::path::Path;

use qtiva_common::{Arch, Platform, QtVersion};
use qtiva_pack::{PackError, PackInfo, PackManifest, PACKS_DIR_ENV};

// ==========================================================================
// Helpers
// ==========================================================================

/// Helper: construct a PackInfo from a manifest string written to a directory.
fn make_pack_info(dir: &Path, manifest_toml: &str) -> PackInfo {
    std::fs::create_dir_all(dir).unwrap();
    let manifest_path = dir.join("manifest.toml");
    std::fs::write(&manifest_path, manifest_toml).unwrap();
    let manifest = PackManifest::read(&manifest_path).unwrap();
    PackInfo {
        path: dir.to_path_buf(),
        manifest,
    }
}

fn linux_qt68_manifest() -> &'static str {
    r#"
[pack]
id = "linux-x86_64-qt68"
platform = "linux"
arch = "x86_64"
qt_version = "6.8.3"
qt_major = 6
qt_minor = 8
pack_version = "0.0.0"
core_version = "0.0.0"
"#
}

fn linux_qt515_manifest() -> &'static str {
    r#"
[pack]
id = "linux-x86_64-qt515"
platform = "linux"
arch = "x86_64"
qt_version = "5.15.18"
qt_major = 5
qt_minor = 15
pack_version = "0.0.0"
core_version = "0.0.0"
"#
}

fn android_arm64_qt68_manifest() -> &'static str {
    r#"
[pack]
id = "android-arm64-v8a-qt68"
platform = "android"
arch = "arm64-v8a"
qt_version = "6.8.3"
qt_major = 6
qt_minor = 8
pack_version = "0.0.0"
core_version = "0.0.0"
"#
}

// ==========================================================================
// Pack manifest reading
// ==========================================================================

#[test]
fn read_valid_manifest_from_file() {
    let dir = std::env::temp_dir().join("qtiva_test_manifest_read");
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();

    let manifest_path = dir.join("manifest.toml");
    std::fs::write(&manifest_path, linux_qt68_manifest()).unwrap();

    let manifest = PackManifest::read(&manifest_path).unwrap();
    assert_eq!(manifest.pack.id, "linux-x86_64-qt68");
    assert_eq!(manifest.pack.platform, Platform::Linux);
    assert_eq!(manifest.pack.qt_major, 6);
    assert_eq!(manifest.pack.qt_minor, 8);

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn invalid_manifest_returns_parse_error() {
    let dir = std::env::temp_dir().join("qtiva_test_manifest_invalid");
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();

    let manifest_path = dir.join("manifest.toml");
    std::fs::write(&manifest_path, "not valid toml {{").unwrap();

    let err = PackManifest::read(&manifest_path).unwrap_err();
    assert!(
        matches!(err, PackError::ManifestParseFailed { .. }),
        "got: {err:?}"
    );

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn missing_manifest_returns_read_error() {
    let err = PackManifest::read(Path::new("/nonexistent/manifest.toml")).unwrap_err();
    assert!(
        matches!(err, PackError::ManifestReadFailed { .. }),
        "got: {err:?}"
    );
}

// ==========================================================================
// select_pack
// ==========================================================================

#[test]
fn select_pack_found() {
    let dir = std::env::temp_dir().join("qtiva_test_select_pack");
    let _ = std::fs::remove_dir_all(&dir);

    let pack = make_pack_info(&dir, linux_qt68_manifest());
    let packs = vec![pack];
    let qt = QtVersion::new(6, 8);

    let found = PackInfo::select_pack(&packs, Platform::Linux, Arch::X86_64, &qt);
    assert!(found.is_some());
    assert_eq!(found.unwrap().manifest.pack.id, "linux-x86_64-qt68");

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn select_pack_not_found() {
    let dir = std::env::temp_dir().join("qtiva_test_select_pack_miss");
    let _ = std::fs::remove_dir_all(&dir);

    let pack = make_pack_info(&dir, linux_qt68_manifest());
    let packs = vec![pack];
    let qt = QtVersion::new(5, 15);

    // Looking for Qt 5.15 but only Qt 6.8 pack exists
    let found = PackInfo::select_pack(&packs, Platform::Linux, Arch::X86_64, &qt);
    assert!(found.is_none());

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn select_pack_from_multiple() {
    let dir = std::env::temp_dir().join("qtiva_test_select_pack_multi");
    let _ = std::fs::remove_dir_all(&dir);

    let packs = vec![
        make_pack_info(&dir.join("pack1"), linux_qt68_manifest()),
        make_pack_info(&dir.join("pack2"), linux_qt515_manifest()),
        make_pack_info(&dir.join("pack3"), android_arm64_qt68_manifest()),
    ];

    // Select Linux Qt 5.15
    let found = PackInfo::select_pack(
        &packs,
        Platform::Linux,
        Arch::X86_64,
        &QtVersion::new(5, 15),
    );
    assert!(found.is_some());
    assert_eq!(found.unwrap().manifest.pack.id, "linux-x86_64-qt515");

    // Select Linux Qt 6.8
    let found = PackInfo::select_pack(&packs, Platform::Linux, Arch::X86_64, &QtVersion::new(6, 8));
    assert!(found.is_some());
    assert_eq!(found.unwrap().manifest.pack.id, "linux-x86_64-qt68");

    // Select Android arm64-v8a Qt 6.8
    let found = PackInfo::select_pack(
        &packs,
        Platform::Android,
        Arch::Arm64V8a,
        &QtVersion::new(6, 8),
    );
    assert!(found.is_some());
    assert_eq!(found.unwrap().manifest.pack.id, "android-arm64-v8a-qt68");

    // Select macOS: nothing matches
    let found = PackInfo::select_pack(&packs, Platform::MacOS, Arch::Arm64, &QtVersion::new(6, 8));
    assert!(found.is_none());

    let _ = std::fs::remove_dir_all(&dir);
}

// ==========================================================================
// qt_versions
// ==========================================================================

#[test]
fn qt_versions_of_a_platform_are_sorted_and_unique() {
    let dir = std::env::temp_dir().join("qtiva_test_qt_versions");
    let _ = std::fs::remove_dir_all(&dir);

    let packs = [
        make_pack_info(&dir.join("a"), linux_qt68_manifest()),
        make_pack_info(&dir.join("b"), linux_qt515_manifest()),
        make_pack_info(&dir.join("c"), linux_qt68_manifest()),
        make_pack_info(&dir.join("d"), android_arm64_qt68_manifest()),
    ];

    assert_eq!(PackInfo::qt_versions(&packs, Platform::Linux), "5.15, 6.8");
    assert_eq!(PackInfo::qt_versions(&packs, Platform::Android), "6.8");
    assert_eq!(PackInfo::qt_versions(&packs, Platform::Windows), "");

    let _ = std::fs::remove_dir_all(&dir);
}

// ==========================================================================
// Integration tests with real packs
// ==========================================================================
// These tests require QTIVA_PACKS_DIR to be set.
// Run with:
//   QTIVA_PACKS_DIR=/path/to/builds/qtiva/packs \
//   cargo test -p qtiva_pack --features with_executables

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn find_all_real_packs() {
    let all = PackInfo::find_all_packs().unwrap();
    assert!(
        !all.is_empty(),
        "Expected at least one pack (QTIVA_PACKS_DIR={})",
        std::env::var(PACKS_DIR_ENV).unwrap_or_default()
    );
    for pack in &all {
        eprintln!(
            "  Pack: {} ({})",
            pack.manifest.pack.id,
            pack.path.display()
        );
    }
}
