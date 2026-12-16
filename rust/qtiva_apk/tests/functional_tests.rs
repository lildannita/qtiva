use std::path::{Path, PathBuf};

use qtiva_apk::{AndroidTools, ApkBadging, ApkError, ApkInfo, RepackedApk};
use qtiva_common::Arch;
use qtiva_test_support::BuildDir;

// ==========================================================================
// API basics (no real APK needed)
// ==========================================================================

#[test]
fn empty_path_returns_error() {
    let err = ApkInfo::analyze(Path::new(""), None).unwrap_err();
    assert!(matches!(err, ApkError::EmptyPath));
}

#[test]
fn nonexistent_apk_returns_error() {
    let err = ApkInfo::analyze(Path::new("/nonexistent/app.apk"), None).unwrap_err();
    assert!(matches!(err, ApkError::ApkNotFound(_)), "got: {err:?}");
}

#[test]
fn non_zip_file_returns_zip_error() {
    let cargo_toml = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("Cargo.toml");
    let err = ApkInfo::analyze(&cargo_toml, None).unwrap_err();
    assert!(matches!(err, ApkError::ZipError { .. }), "got: {err:?}");
}

// ==========================================================================
// Integration tests with real APK files and packs
// ==========================================================================
// These tests require QTIVA_BUILD_DIR (a build with the test apps and Android agents)
// and QTIVA_PACKS_DIR (read by qtiva_pack to find the packs). Run with:
//   QTIVA_BUILD_DIR=/path/to/builds/<preset> \
//   QTIVA_PACKS_DIR=/path/to/builds/<preset>/packs \
//   cargo test -p qtiva_apk --features with_executables

/// `test_apps/qt-{full version}/android-{abi}/apk/{app_name}.apk`, `qt` is major.minor
fn find_test_apk(build: &BuildDir, qt: &str, abi: &str, app_name: &str) -> Option<PathBuf> {
    let path = build
        .find_test_apps(qt, "android", abi)?
        .join("apk")
        .join(format!("{app_name}.apk"));
    path.is_file().then_some(path)
}

// ==========================================================================
// APK analysis
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_qt6_arm64_apk() {
    let build = BuildDir::from_env();

    let apk_path = find_test_apk(&build, "6.8", "arm64-v8a", "qtwidgets_app")
        .or_else(|| find_test_apk(&build, "6.5", "arm64-v8a", "qtwidgets_app"))
        .expect("No Qt6 arm64-v8a APK found in test_apps");

    let info = ApkInfo::analyze(&apk_path, None).unwrap();
    println!("  Analyzed: {} -> {:?}", apk_path.display(), info);

    assert!(info.architectures().contains(&Arch::Arm64V8a));
    assert_eq!(info.qt_version().major(), 6);
    assert!(info.qt_version().minor() > 0, "minor should be detected");
    assert!(!info.qt_libs().is_empty());
    assert!(!info.app_libs().is_empty());
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_qt5_arm64_apk() {
    let build = BuildDir::from_env();

    let apk_path = find_test_apk(&build, "5.15", "arm64-v8a", "qtwidgets_app")
        .expect("No Qt5 arm64-v8a APK found in test_apps");

    let info = ApkInfo::analyze(&apk_path, None).unwrap();
    println!("  Analyzed: {} -> {:?}", apk_path.display(), info);

    assert!(info.architectures().contains(&Arch::Arm64V8a));
    assert_eq!(info.qt_version().major(), 5);
    assert_eq!(info.qt_version().minor(), 15);
    assert!(!info.qt_libs().is_empty());
    assert!(!info.app_libs().is_empty());
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_qt6_x86_64_apk() {
    let build = BuildDir::from_env();

    let apk_path = find_test_apk(&build, "6.8", "x86_64", "qtwidgets_app")
        .or_else(|| find_test_apk(&build, "6.5", "x86_64", "qtwidgets_app"))
        .expect("No Qt6 x86_64 APK found in test_apps");

    let info = ApkInfo::analyze(&apk_path, None).unwrap();
    println!("  Analyzed: {} -> {:?}", apk_path.display(), info);

    assert!(info.architectures().contains(&Arch::X86_64));
    assert_eq!(info.qt_version().major(), 6);
    assert!(info.qt_version().minor() > 0);
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn analyze_with_abi_hint() {
    let build = BuildDir::from_env();

    let apk_path = find_test_apk(&build, "6.8", "arm64-v8a", "qtwidgets_app")
        .or_else(|| find_test_apk(&build, "6.5", "arm64-v8a", "qtwidgets_app"))
        .expect("No Qt6 arm64-v8a APK found in test_apps");

    let info = ApkInfo::analyze(&apk_path, Some(Arch::Arm64V8a)).unwrap();
    assert_eq!(info.qt_version().major(), 6);
}

// ==========================================================================
// Android tools discovery
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn discover_android_tools() {
    let tools = AndroidTools::discover();
    match tools {
        Ok(t) => {
            println!("  adb: {}", t.adb().display());
            println!("  aapt2: {}", t.aapt2().display());
            println!("  zipalign: {}", t.zipalign().display());
            println!("  apksigner: {}", t.apksigner().display());
            println!("  patchelf: {}", t.patchelf().display());
            println!("  keystore: {}", t.debug_keystore().display());
        }
        Err(e) => {
            println!("  Android tools not available (expected in CI): {e}");
        }
    }
}

// ==========================================================================
// APK badging (xmltree parsing)
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn parse_badging_qt5() {
    let build = BuildDir::from_env();
    let tools = AndroidTools::discover().expect("Android tools required");

    let apk_path = find_test_apk(&build, "5.15", "arm64-v8a", "qtquick_app")
        .expect("No Qt5 arm64 qtquick APK found");

    let badging = ApkBadging::parse(&tools, &apk_path).unwrap();
    println!(
        "  Qt5 badging: package={}, activity={}, lib_name={}",
        badging.package(),
        badging.activity(),
        badging.lib_name()
    );

    assert!(!badging.package().is_empty());
    assert!(!badging.activity().is_empty());
    assert_eq!(badging.lib_name(), "qtquick_app");
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn parse_badging_qt6() {
    let build = BuildDir::from_env();
    let tools = AndroidTools::discover().expect("Android tools required");

    let apk_path = find_test_apk(&build, "6.8", "arm64-v8a", "qtwidgets_app")
        .or_else(|| find_test_apk(&build, "6.5", "arm64-v8a", "qtwidgets_app"))
        .expect("No Qt6 arm64 qtwidgets APK found");

    let badging = ApkBadging::parse(&tools, &apk_path).unwrap();
    println!(
        "  Qt6 badging: package={}, activity={}, lib_name={}",
        badging.package(),
        badging.activity(),
        badging.lib_name()
    );

    assert!(!badging.package().is_empty());
    assert!(!badging.activity().is_empty());
    assert_eq!(badging.lib_name(), "qtwidgets_app");
}

// ==========================================================================
// Full repack pipeline
// ==========================================================================

fn do_repack_apk_smoke(apk_path: &Path) {
    use qtiva_common::Platform;
    use qtiva_pack::PackInfo;

    let packs = PackInfo::find_all_packs().unwrap();
    let tools = AndroidTools::discover().unwrap();

    let info = ApkInfo::analyze(&apk_path, None).unwrap();
    let abi = *info.architectures().first().unwrap();

    let pack = PackInfo::select_pack(&packs, Platform::Android, abi, info.qt_version())
        .expect("No matching pack found for APK");

    // Parse badging on original APK before repack
    let badging = ApkBadging::parse(&tools, &apk_path).unwrap();
    println!("  lib_name: {}", badging.lib_name());

    // Use pack's qt_deps_dir as the primary Qt libs source for testing
    let qt_libs_dir = pack.qt_deps_dir();

    let result = RepackedApk::repack(
        &apk_path,
        &info,
        abi,
        pack,
        &tools,
        badging.lib_name(),
        &qt_libs_dir,
        None,
    )
    .unwrap();

    let signed = result.signed_apk();
    assert!(
        signed.is_file(),
        "Signed APK should exist: {}",
        signed.display()
    );

    // Verify the repacked APK has the same filename as the original
    assert_eq!(
        signed.file_name().unwrap(),
        apk_path.file_name().unwrap(),
        "Repacked APK should keep the original filename"
    );

    println!("  Repacked APK: {}", signed.display());
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn repack_apk_smoke() {
    let build = BuildDir::from_env();
    let apk_path = find_test_apk(&build, "6.8", "arm64-v8a", "qtwidgets_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "6.5", "arm64-v8a", "qtwidgets_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "5.15", "arm64-v8a", "qtwidgets_app").unwrap();
    do_repack_apk_smoke(&apk_path);

    let apk_path = find_test_apk(&build, "6.8", "arm64-v8a", "qtquick_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "6.5", "arm64-v8a", "qtquick_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "5.15", "arm64-v8a", "qtquick_app").unwrap();
    do_repack_apk_smoke(&apk_path);

    let apk_path = find_test_apk(&build, "6.8", "x86_64", "qtwidgets_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "6.5", "x86_64", "qtwidgets_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "5.15", "x86_64", "qtwidgets_app").unwrap();
    do_repack_apk_smoke(&apk_path);

    let apk_path = find_test_apk(&build, "6.8", "x86_64", "qtquick_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "6.5", "x86_64", "qtquick_app").unwrap();
    do_repack_apk_smoke(&apk_path);
    let apk_path = find_test_apk(&build, "5.15", "x86_64", "qtquick_app").unwrap();
    do_repack_apk_smoke(&apk_path);
}
