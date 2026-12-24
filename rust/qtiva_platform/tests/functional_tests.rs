use std::path::{Path, PathBuf};

use qtiva_pack::PackInfo;
use qtiva_platform::{BinaryInfo, PlatformError};
use qtiva_test_support::BuildDir;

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
// These tests require QTIVA_BUILD_DIR (a build with the test apps) and QTIVA_PACKS_DIR
// (read by qtiva_pack to find the packs). Run with:
//   QTIVA_BUILD_DIR=/path/to/builds/<preset> \
//   QTIVA_PACKS_DIR=/path/to/builds/<preset>/packs \
//   cargo test --features with_executables

/// Any desktop build of a test app and the Qt version from its directory name.
/// Layout: `test_apps/qt-{full version}/{platform}-{arch}/bin/{app_name}`.
fn find_desktop_app(app_name: &str) -> (PathBuf, String) {
    let test_apps = BuildDir::from_env().test_apps_root();
    for entry in std::fs::read_dir(&test_apps).unwrap() {
        let qt_dir = entry.unwrap().path();
        let dir_name = qt_dir.file_name().unwrap().to_str().unwrap();
        let Some(qt_version) = dir_name.strip_prefix("qt-") else {
            continue;
        };
        for platform_dir in std::fs::read_dir(&qt_dir).unwrap() {
            let bin = platform_dir.unwrap().path().join("bin").join(app_name);
            if bin.is_file() {
                return (bin, qt_version.to_string());
            }
        }
    }
    panic!(
        "no {app_name} in {}: build the test apps",
        test_apps.display()
    );
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_no_qt_app() {
    let (bin, _) = find_desktop_app("no_qt_app");
    let info = BinaryInfo::analyze(&bin).unwrap();
    assert!(
        info.qt_version().is_none(),
        "no_qt_app should have no Qt deps"
    );
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_qt_widgets_app() {
    let (bin, expected_version) = find_desktop_app("widgets_app");
    let info = BinaryInfo::analyze(&bin).unwrap();
    let qt = info.qt_version().expect("widgets_app must have Qt deps");
    let expected_major: u32 = expected_version.split('.').next().unwrap().parse().unwrap();
    assert_eq!(qt.major(), expected_major);
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn select_pack_for_analyzed_binary() {
    let all_packs = PackInfo::find_all_packs().unwrap();
    let (bin, _) = find_desktop_app("widgets_app");
    let info = BinaryInfo::analyze(&bin).unwrap();
    let qt = info.qt_version().expect("widgets_app must have Qt deps");

    let pack = PackInfo::select_pack(&all_packs, info.platform(), info.arch(), qt)
        .expect("no pack for widgets_app: build the agents");
    assert!(
        pack.agent_lib_path().exists(),
        "Agent lib must exist in pack"
    );
}
