use std::path::{Path, PathBuf};

use qtiva_pack::PackInfo;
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
