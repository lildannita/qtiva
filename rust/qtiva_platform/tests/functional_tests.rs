use std::path::{Path, PathBuf};

use qtiva_common::{Arch, Platform, QtVersion};
use qtiva_pack::{PackError, PackInfo, PackManifest, PACKS_DIR_ENV};
use qtiva_platform::{BinaryInfo, PlatformError};

// ==========================================================================
// API basics
// ==========================================================================

#[test]
fn empty_path_returns_error() {
    let err = BinaryInfo::analyze(Path::new("")).unwrap_err();
    assert!(matches!(err, PlatformError::EmptyPath));
}

#[test]
fn nonexistent_file_returns_error() {
    let err = BinaryInfo::analyze(Path::new("/nonexistent/binary")).unwrap_err();
    assert!(
        matches!(err, PlatformError::BinaryNotFound(_)),
        "got: {err:?}"
    );
}

#[test]
fn non_binary_file_returns_parse_error() {
    // Use Cargo.toml as a non-binary file
    let cargo_toml = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("Cargo.toml");
    let err = BinaryInfo::analyze(&cargo_toml).unwrap_err();
    assert!(
        matches!(
            err,
            PlatformError::ParseFailed { .. } | PlatformError::UnsupportedFormat(_)
        ),
        "got: {err:?}"
    );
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

    // Note: Arch::Arm64.as_ref() == "arm64", but the Android pack has arch "arm64-v8a",
    // so select_pack with Arch::Arm64 won't match. Android pack selection will be handled
    // by qtiva_apk with its own matching logic.

    // Select macOS — nothing matches
    let found = PackInfo::select_pack(&packs, Platform::MacOS, Arch::Arm64, &QtVersion::new(6, 8));
    assert!(found.is_none());

    let _ = std::fs::remove_dir_all(&dir);
}

// ==========================================================================
// Integration tests with real binaries and packs
// ==========================================================================
// These tests require QTIVA_PACKS_DIR and QTIVA_TEST_APPS_DIR to be set.
// Run with:
//   QTIVA_PACKS_DIR=/path/to/builds/qtiva/packs \
//   QTIVA_TEST_APPS_DIR=/path/to/builds/qtiva/test_apps \
//   cargo test --features with_executables

fn resolve_env_dir(env_name: &str) -> PathBuf {
    let path =
        PathBuf::from(std::env::var(env_name).unwrap_or_else(|_| panic!("{env_name} is not set")));

    assert!(
        path.is_dir(),
        "{env_name} does not point to an existing directory: {}",
        path.display()
    );

    path
}

/// Helper: get test apps dir from env.
fn test_apps_dir() -> PathBuf {
    resolve_env_dir("QTIVA_TEST_APPS_DIR")
}

/// Helper: find a desktop binary in test_apps dir.
/// Looks for `test_apps/qt-{qt_version}/{platform}-{arch}/bin/{app_name}`.
#[allow(dead_code)]
fn find_test_app(
    test_apps: &Path,
    qt_version: &str,
    platform: &str,
    arch: &str,
    app_name: &str,
) -> Option<PathBuf> {
    let path = test_apps
        .join(format!("qt-{qt_version}"))
        .join(format!("{platform}-{arch}"))
        .join("bin")
        .join(app_name);
    if path.is_file() {
        Some(path)
    } else {
        None
    }
}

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

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_no_qt_app() {
    let test_apps = test_apps_dir();
    // Find any no_qt_app binary
    for entry in std::fs::read_dir(&test_apps).unwrap() {
        let qt_dir = entry.unwrap().path();
        if !qt_dir.is_dir() {
            continue;
        }
        for platform_dir in std::fs::read_dir(&qt_dir).unwrap() {
            let pd = platform_dir.unwrap().path();
            let bin = pd.join("bin").join("no_qt_app");
            if bin.is_file() {
                let info = BinaryInfo::analyze(&bin).unwrap();
                assert!(
                    info.qt_version().is_none(),
                    "no_qt_app should have no Qt deps"
                );
                return;
            }
        }
    }
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_qt_widgets_app() {
    let test_apps = test_apps_dir();
    // Find any qtwidgets_app binary
    for entry in std::fs::read_dir(&test_apps).unwrap() {
        let qt_dir = entry.unwrap().path();
        if !qt_dir.is_dir() {
            continue;
        }
        let qt_version_str = qt_dir
            .file_name()
            .unwrap()
            .to_str()
            .unwrap()
            .strip_prefix("qt-")
            .unwrap_or("");

        for platform_dir in std::fs::read_dir(&qt_dir).unwrap() {
            let pd = platform_dir.unwrap().path();
            if pd
                .file_name()
                .unwrap()
                .to_str()
                .unwrap()
                .starts_with("android")
            {
                continue; // Skip Android dirs - those have APKs, not desktop binaries
            }
            let bin = pd.join("bin").join("qtwidgets_app");
            if !bin.is_file() {
                continue;
            }

            let info = BinaryInfo::analyze(&bin).unwrap();
            let qt = info.qt_version().expect("qtwidgets_app must have Qt deps");
            eprintln!(
                "  Analyzed {} -> Qt {}.{}, arch {:?}",
                bin.display(),
                qt.major(),
                qt.minor(),
                info.arch()
            );

            // Verify Qt major matches the directory name
            let expected_major: u32 = qt_version_str.split('.').next().unwrap().parse().unwrap();
            assert_eq!(qt.major(), expected_major);
            return;
        }
    }
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn select_pack_for_analyzed_binary() {
    let test_apps = test_apps_dir();
    let all_packs = PackInfo::find_all_packs().unwrap();

    // Find any Qt desktop app, analyze it, then select a pack from the loaded set
    for entry in std::fs::read_dir(&test_apps).unwrap() {
        let qt_dir = entry.unwrap().path();
        if !qt_dir.is_dir() {
            continue;
        }
        for platform_dir in std::fs::read_dir(&qt_dir).unwrap() {
            let pd = platform_dir.unwrap().path();
            if pd
                .file_name()
                .unwrap()
                .to_str()
                .unwrap()
                .starts_with("android")
            {
                continue;
            }
            let bin = pd.join("bin").join("qtwidgets_app");
            if !bin.is_file() {
                continue;
            }

            let info = BinaryInfo::analyze(&bin).unwrap();
            let qt = match info.qt_version() {
                Some(qt) => qt,
                None => continue,
            };

            let pack = PackInfo::select_pack(&all_packs, info.platform(), info.arch(), qt);
            match pack {
                Some(p) => {
                    eprintln!("  Selected pack: {}", p.manifest.pack.id);
                    assert!(p.agent_lib_path().exists(), "Agent lib must exist in pack");
                }
                None => {
                    eprintln!("  No pack found (expected if packs not built for this Qt version)");
                }
            }
            return;
        }
    }
}
