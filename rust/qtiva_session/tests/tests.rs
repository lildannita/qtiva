use serial_test::serial;
use std::path::{Path, PathBuf};
use std::process::Command;

use qtiva_apk::ApkError;
use qtiva_session::{LaunchInfo, LaunchKind, Session, SessionError};
use qtiva_test_support::BuildDir;

// ==========================================================================
// Constants: all Qt versions and app names that must be present
// ==========================================================================

const QT_VERSIONS: &[&str] = &["5.15", "6.5", "6.8"];
const APP_NAMES: &[&str] = &["widgets_app", "quick_app"];
const ANDROID_ABIS: &[&str] = &["arm64-v8a", "x86_64"];

// ==========================================================================
// Helpers: env vars
// ==========================================================================

/// Read QTIVA_TEST_ANDROID_DEVICE. Empty string means "auto-detect single device".
fn android_device_hint() -> String {
    std::env::var("QTIVA_TEST_ANDROID_DEVICE").unwrap_or_default()
}

// ==========================================================================
// Helpers: host platform
// ==========================================================================

fn host_platform_arch() -> (&'static str, &'static str) {
    #[cfg(target_os = "linux")]
    {
        ("linux", "x86_64")
    }
    #[cfg(target_os = "macos")]
    {
        ("macos", "arm64")
    }
    #[cfg(target_os = "windows")]
    {
        ("windows", "x86_64")
    }
}

// ==========================================================================
// Helpers: test app paths
// ==========================================================================

/// Desktop binary: `test_apps/qt-{full version}/{platform}-{arch}/bin/{app}`
fn desktop_app_path(build: &BuildDir, qt: &str, app: &str) -> PathBuf {
    let (platform, arch) = host_platform_arch();
    build.test_apps(qt, platform, arch).join("bin").join(app)
}

/// APK: `test_apps/qt-{full version}/android-{abi}/apk/{app}.apk`
fn apk_path(build: &BuildDir, qt: &str, abi: &str, app: &str) -> PathBuf {
    build
        .test_apps(qt, "android", abi)
        .join("apk")
        .join(format!("{app}.apk"))
}

/// Qt libs directory from the pack matching the given Qt version and ABI.
/// `packs/{qtiva-pack-android-{abi}-qt{major}{minor}}/lib`
fn pack_qt_libs_dir(build: &BuildDir, abi: &str, qt: &str) -> String {
    let packs_dir = build.packs();
    let parts: Vec<&str> = qt.split('.').collect();
    let tag = format!("qt{}{}", parts[0], parts[1]);
    let pack_name = format!("qtiva-pack-android-{abi}-{tag}");
    packs_dir.join(pack_name).join("lib").display().to_string()
}

// ==========================================================================
// Helpers: detect connected device ABI
// ==========================================================================

/// Get the primary ABI of the connected Android device via `adb shell getprop`.
/// Returns the ABI string (e.g. "x86_64", "arm64-v8a").
fn detect_device_abi() -> String {
    let device_hint = android_device_hint();
    let mut cmd = Command::new("adb");
    if !device_hint.is_empty() {
        cmd.arg("-s").arg(&device_hint);
    }
    cmd.arg("shell").arg("getprop").arg("ro.product.cpu.abi");

    let output = cmd
        .output()
        .expect("Failed to run `adb shell getprop ro.product.cpu.abi`");
    assert!(
        output.status.success(),
        "adb getprop failed: {}",
        String::from_utf8_lossy(&output.stderr)
    );

    String::from_utf8_lossy(&output.stdout).trim().to_string()
}

// ==========================================================================
// Helpers: workspace builder
// ==========================================================================

struct TestWorkspace {
    _dir: tempfile::TempDir,
    config_path: PathBuf,
}

impl TestWorkspace {
    fn config_path(&self) -> &Path {
        &self.config_path
    }
}

struct AppSpec {
    app_id: String,
    desktop_path: Option<PathBuf>,
    apk_path: Option<PathBuf>,
    android_arch: String,
    android_device: String,
    android_qt_libs: String,
}

struct WorkspaceBuilder {
    project_name: String,
    apps: Vec<AppSpec>,
    record: bool,
    playback_scripts: Vec<String>,
}

impl WorkspaceBuilder {
    fn new(project_name: &str) -> Self {
        Self {
            project_name: project_name.into(),
            apps: Vec::new(),
            record: false,
            playback_scripts: Vec::new(),
        }
    }

    fn add_desktop_app(mut self, app_id: &str, binary_path: &Path) -> Self {
        self.apps.push(AppSpec {
            app_id: app_id.into(),
            desktop_path: Some(binary_path.to_path_buf()),
            apk_path: None,
            android_arch: String::new(),
            android_device: String::new(),
            android_qt_libs: String::new(),
        });
        self
    }

    fn add_android_app(
        mut self,
        app_id: &str,
        apk_path: &Path,
        arch: &str,
        device: &str,
        qt_libs: &str,
    ) -> Self {
        self.apps.push(AppSpec {
            app_id: app_id.into(),
            desktop_path: None,
            apk_path: Some(apk_path.to_path_buf()),
            android_arch: arch.into(),
            android_device: device.into(),
            android_qt_libs: qt_libs.into(),
        });
        self
    }

    fn record_mode(mut self) -> Self {
        self.record = true;
        self
    }

    fn playback_mode(mut self, scripts: &[&str]) -> Self {
        self.playback_scripts = scripts.iter().map(|s| s.to_string()).collect();
        self
    }

    fn build(self) -> TestWorkspace {
        let dir = tempfile::tempdir().expect("Failed to create temp dir");
        let base = dir.path();

        let mappings_dir = base.join("mappings");
        std::fs::create_dir_all(&mappings_dir).unwrap();
        let scripts_dir = base.join("scripts");
        std::fs::create_dir_all(&scripts_dir).unwrap();
        let output_dir = base.join("output");
        std::fs::create_dir_all(&output_dir).unwrap();

        for app in &self.apps {
            let mapping_path = mappings_dir.join(format!("{}.yaml", app.app_id));
            std::fs::write(
                &mapping_path,
                "- id: test_element\n  path: MainWindow/QPushButton\n  description: \"test\"\n",
            )
            .unwrap();
        }

        let mut script_paths = Vec::new();
        for (i, name) in self.playback_scripts.iter().enumerate() {
            let path = scripts_dir.join(name);
            std::fs::write(&path, format!("// Test script {i}\n")).unwrap();
            script_paths.push(format!("./scripts/{name}"));
        }

        let mut yaml = format!("project: {}\n\napps:\n", self.project_name);
        for app in &self.apps {
            yaml.push_str(&format!("  {}:\n", app.app_id));
            yaml.push_str(&format!("    mapping: ./mappings/{}.yaml\n", app.app_id));
            yaml.push_str("    profiles:\n");

            if let Some(ref path) = app.desktop_path {
                let (platform, _) = host_platform_arch();
                yaml.push_str(&format!("      {platform}:\n"));
                yaml.push_str(&format!("        path: {}\n", path.display()));
            }
            if let Some(ref apk) = app.apk_path {
                yaml.push_str("      android:\n");
                yaml.push_str(&format!("        apk: {}\n", apk.display()));
                if !app.android_arch.is_empty() {
                    yaml.push_str(&format!("        architecture: {}\n", app.android_arch));
                }
                if !app.android_device.is_empty() {
                    yaml.push_str(&format!("        device: {}\n", app.android_device));
                }
                if !app.android_qt_libs.is_empty() {
                    yaml.push_str(&format!("        qt_libs: {}\n", app.android_qt_libs));
                }
            }
        }

        if self.record {
            yaml.push_str(&format!(
                "\nrecord:\n  output_dir: {}\n",
                output_dir.display()
            ));
        }
        if !script_paths.is_empty() {
            yaml.push_str("\nplayback:\n  scripts:\n");
            for sp in &script_paths {
                yaml.push_str(&format!("    - {sp}\n"));
            }
        }

        let config_path = base.join("qtiva.yml");
        std::fs::write(&config_path, &yaml).unwrap();

        TestWorkspace {
            _dir: dir,
            config_path,
        }
    }
}

// ==========================================================================
// Verify all expected test binaries and APKs exist
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn all_desktop_binaries_present() {
    let build = BuildDir::from_env();
    for qt in QT_VERSIONS {
        for app in APP_NAMES {
            let path = desktop_app_path(&build, qt, app);
            assert!(path.is_file(), "Missing desktop binary: {}", path.display());
        }
    }
}

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn all_apks_both_abis_present() {
    let build = BuildDir::from_env();
    for qt in QT_VERSIONS {
        for abi in ANDROID_ABIS {
            for app in APP_NAMES {
                let path = apk_path(&build, qt, abi, app);
                assert!(path.is_file(), "Missing APK: {}", path.display());
            }
        }
    }
}

#[test]
#[cfg_attr(not(feature = "with_apks"), ignore)]
fn all_apks_for_device_abi_present() {
    let build = BuildDir::from_env();
    let abi = detect_device_abi();
    println!("  Device ABI: {abi}");

    for qt in QT_VERSIONS {
        for app in APP_NAMES {
            let path = apk_path(&build, qt, &abi, app);
            assert!(path.is_file(), "Missing APK for {abi}: {}", path.display());
        }
    }
}

// ==========================================================================
// Desktop: launch every Qt version × every app (playback)
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn launch_desktop_all_versions_playback() {
    let build = BuildDir::from_env();

    for qt in QT_VERSIONS {
        for app_name in APP_NAMES {
            let bin = desktop_app_path(&build, qt, app_name);

            let ws = WorkspaceBuilder::new("test_desktop")
                .add_desktop_app("app", &bin)
                .playback_mode(&["test.js"])
                .build();

            let path_str = ws.config_path().display().to_string();
            let args = [path_str.as_str(), "--playback"];
            let mut session = Session::new(&args).unwrap();
            let info = session.launch("app", None).unwrap();

            assert_eq!(info.app_id(), "app");
            let cmd = match info.kind() {
                LaunchKind::Desktop(cmd) => cmd,
                _ => panic!("Expected Desktop launch for {app_name} qt-{qt}"),
            };

            assert_eq!(cmd.executable(), bin);
            assert_eq!(cmd.env()["QTIVA_LAUNCH_MODE"], "playback");
            assert_eq!(cmd.env()["QTIVA_APP_ID"], "app");
            assert_eq!(cmd.env()["QTIVA_IPC_SERVER_NAME"], "qtiva_app_app_0");
            assert_eq!(cmd.ipc_server_name(), "qtiva_app_app_0");
            assert!(!info.mapping().is_empty());

            println!("  OK: desktop playback {app_name} qt-{qt}");
        }
    }
}

// ==========================================================================
// Desktop: launch every Qt version × every app (record)
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn launch_desktop_all_versions_record() {
    let build = BuildDir::from_env();

    for qt in QT_VERSIONS {
        for app_name in APP_NAMES {
            let bin = desktop_app_path(&build, qt, app_name);

            let ws = WorkspaceBuilder::new("test_record")
                .add_desktop_app("app", &bin)
                .record_mode()
                .build();

            let path_str = ws.config_path().display().to_string();
            let args = [path_str.as_str(), "--record"];
            let mut session = Session::new(&args).unwrap();
            let info = session.launch("app", None).unwrap();

            let cmd = match info.kind() {
                LaunchKind::Desktop(cmd) => cmd,
                _ => panic!("Expected Desktop launch for {app_name} qt-{qt}"),
            };
            assert_eq!(cmd.env()["QTIVA_LAUNCH_MODE"], "record");

            println!("  OK: desktop record {app_name} qt-{qt}");
        }
    }
}

// ==========================================================================
// Desktop: multi-app launch with global run_index
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn launch_desktop_multi_app_run_index() {
    let build = BuildDir::from_env();
    let qt = QT_VERSIONS[0];
    let bin_widgets = desktop_app_path(&build, qt, "widgets_app");
    let bin_quick = desktop_app_path(&build, qt, "quick_app");

    let ws = WorkspaceBuilder::new("test_multi")
        .add_desktop_app("sender", &bin_widgets)
        .add_desktop_app("receiver", &bin_quick)
        .playback_mode(&["test.js"])
        .build();

    let path_str = ws.config_path().display().to_string();
    let args = [path_str.as_str(), "--playback"];
    let mut session = Session::new(&args).unwrap();

    let i1 = session.launch("sender", None).unwrap();
    let i2 = session.launch("receiver", None).unwrap();
    let i3 = session.launch("sender", None).unwrap();

    let name = |info: &LaunchInfo| match info.kind() {
        LaunchKind::Desktop(cmd) => cmd.ipc_server_name().to_string(),
        _ => panic!("Expected Desktop"),
    };

    assert_eq!(name(&i1), "qtiva_app_sender_0");
    assert_eq!(name(&i2), "qtiva_app_receiver_1");
    assert_eq!(name(&i3), "qtiva_app_sender_2");
}

// ==========================================================================
// Desktop: error case
// ==========================================================================

#[test]
#[cfg_attr(not(feature = "with_executables"), ignore)]
fn launch_desktop_app_not_found() {
    let build = BuildDir::from_env();
    let bin = desktop_app_path(&build, QT_VERSIONS[0], APP_NAMES[0]);

    let ws = WorkspaceBuilder::new("test_err")
        .add_desktop_app("real_app", &bin)
        .playback_mode(&["test.js"])
        .build();

    let path_str = ws.config_path().display().to_string();
    let args = [path_str.as_str(), "--playback"];
    let mut session = Session::new(&args).unwrap();

    let err = session.launch("nonexistent", None).unwrap_err();
    assert!(matches!(err, SessionError::AppNotFound(_)), "got: {err:?}");
}

// ==========================================================================
// Android: launch every Qt version × every app (playback) + close
// ==========================================================================

#[test]
#[serial]
#[cfg_attr(not(feature = "with_apks"), ignore)]
fn launch_android_all_versions_playback() {
    let build = BuildDir::from_env();
    let device = android_device_hint();
    let abi = detect_device_abi();
    println!("  Device ABI: {abi}");

    for qt in QT_VERSIONS {
        for app_name in APP_NAMES {
            let apk = apk_path(&build, qt, &abi, app_name);
            let qt_libs = pack_qt_libs_dir(&build, &abi, qt);

            let ws = WorkspaceBuilder::new("test_android")
                .add_android_app("app", &apk, &abi, &device, &qt_libs)
                .playback_mode(&["test.js"])
                .build();

            let path_str = ws.config_path().display().to_string();
            let args = [path_str.as_str(), "--playback"];
            let mut session = Session::new(&args).unwrap();
            let info = session.launch("app", Some("android")).unwrap();

            assert_eq!(info.app_id(), "app");
            let al = match info.kind() {
                LaunchKind::Android(al) => al,
                _ => panic!("Expected Android launch for {app_name} qt-{qt}"),
            };

            assert!(al.port() >= 38100);
            assert!(!info.mapping().is_empty());

            al.close().unwrap();
            println!(
                "  OK: android playback {app_name} qt-{qt} (port {})",
                al.port()
            );
        }
    }
}

// ==========================================================================
// Android: launch every Qt version × every app (record) + close
// ==========================================================================

#[test]
#[serial]
#[cfg_attr(not(feature = "with_apks"), ignore)]
fn launch_android_all_versions_record() {
    let build = BuildDir::from_env();
    let device = android_device_hint();
    let abi = detect_device_abi();

    for qt in QT_VERSIONS {
        for app_name in APP_NAMES {
            let apk = apk_path(&build, qt, &abi, app_name);
            let qt_libs = pack_qt_libs_dir(&build, &abi, qt);

            let ws = WorkspaceBuilder::new("test_android_rec")
                .add_android_app("app", &apk, &abi, &device, &qt_libs)
                .record_mode()
                .build();

            let path_str = ws.config_path().display().to_string();
            let args = [path_str.as_str(), "--record"];
            let mut session = Session::new(&args).unwrap();
            let info = session.launch("app", Some("android")).unwrap();

            if let LaunchKind::Android(ref al) = info.kind() {
                al.close().unwrap();
                println!("  OK: android record {app_name} qt-{qt}");
            } else {
                panic!("Expected Android launch for {app_name} qt-{qt}");
            }
        }
    }
}

// ==========================================================================
// Android: multi-app (two different apps, same device)
// ==========================================================================

#[test]
#[serial]
#[cfg_attr(not(feature = "with_apks"), ignore)]
fn launch_android_multi_app() {
    let build = BuildDir::from_env();
    let device = android_device_hint();
    let abi = detect_device_abi();
    let qt = QT_VERSIONS[0];

    let apk_widgets = apk_path(&build, qt, &abi, "widgets_app");
    let apk_quick = apk_path(&build, qt, &abi, "quick_app");
    let qt_libs = pack_qt_libs_dir(&build, &abi, qt);

    let ws = WorkspaceBuilder::new("test_multi_android")
        .add_android_app("widgets", &apk_widgets, &abi, &device, &qt_libs)
        .add_android_app("quick", &apk_quick, &abi, &device, &qt_libs)
        .playback_mode(&["test.js"])
        .build();

    let path_str = ws.config_path().display().to_string();
    let args = [path_str.as_str(), "--playback"];
    let mut session = Session::new(&args).unwrap();

    let i1 = session.launch("widgets", Some("android")).unwrap();
    let i2 = session.launch("quick", Some("android")).unwrap();

    let port1 = match i1.kind() {
        LaunchKind::Android(al) => al.port(),
        _ => panic!("Expected Android"),
    };
    let port2 = match i2.kind() {
        LaunchKind::Android(al) => al.port(),
        _ => panic!("Expected Android"),
    };

    assert_ne!(port1, port2, "Two apps must use different ports");
    println!("  Ports: {port1}, {port2}");

    if let LaunchKind::Android(ref al) = i1.kind() {
        al.close().unwrap();
    }
    if let LaunchKind::Android(ref al) = i2.kind() {
        al.close().unwrap();
    }
}

// ==========================================================================
// Android: a second copy of a running app
// ==========================================================================

#[test]
#[serial]
#[cfg_attr(not(feature = "with_apks"), ignore)]
fn launch_android_second_copy() {
    let build = BuildDir::from_env();
    let device = android_device_hint();
    let abi = detect_device_abi();
    let qt = QT_VERSIONS[0];

    let apk = apk_path(&build, qt, &abi, "widgets_app");
    let qt_libs = pack_qt_libs_dir(&build, &abi, qt);

    let ws = WorkspaceBuilder::new("test_android_second_copy")
        .add_android_app("app", &apk, &abi, &device, &qt_libs)
        .add_android_app("same_apk", &apk, &abi, &device, &qt_libs)
        .playback_mode(&["test.js"])
        .build();

    let path_str = ws.config_path().display().to_string();
    let args = [path_str.as_str(), "--playback"];
    let mut session = Session::new(&args).unwrap();

    let info = session.launch("app", Some("android")).unwrap();
    for app_id in ["app", "same_apk"] {
        let err = session.launch(app_id, Some("android")).unwrap_err();
        assert!(
            matches!(err, SessionError::Apk(ApkError::AlreadyRunning { .. })),
            "got: {err:?}"
        );
    }
    let LaunchKind::Android(al) = info.kind() else {
        panic!("Expected Android");
    };
    al.close().unwrap();

    // A closed app may be launched again
    let info = session.launch("app", Some("android")).unwrap();
    let LaunchKind::Android(al) = info.kind() else {
        panic!("Expected Android");
    };
    al.close().unwrap();
}

// ==========================================================================
// Mixed: desktop + android
// ==========================================================================

#[test]
#[serial]
#[cfg_attr(not(all(feature = "with_executables", feature = "with_apks")), ignore)]
fn launch_mixed_desktop_and_android() {
    let build = BuildDir::from_env();
    let device = android_device_hint();
    let abi = detect_device_abi();
    let qt = QT_VERSIONS[0];

    let bin = desktop_app_path(&build, qt, "widgets_app");
    let apk = apk_path(&build, qt, &abi, "widgets_app");
    let qt_libs = pack_qt_libs_dir(&build, &abi, qt);

    let ws = WorkspaceBuilder::new("test_mixed")
        .add_desktop_app("desktop_app", &bin)
        .add_android_app("android_app", &apk, &abi, &device, &qt_libs)
        .playback_mode(&["test.js"])
        .build();

    let path_str = ws.config_path().display().to_string();
    let args = [path_str.as_str(), "--playback"];
    let mut session = Session::new(&args).unwrap();

    let i1 = session.launch("desktop_app", None).unwrap();
    let i2 = session.launch("android_app", Some("android")).unwrap();

    match i1.kind() {
        LaunchKind::Desktop(cmd) => {
            assert_eq!(cmd.ipc_server_name(), "qtiva_app_desktop_app_0");
        }
        _ => panic!("Expected Desktop"),
    }

    match i2.kind() {
        LaunchKind::Android(al) => {
            println!("  Android port: {}", al.port());
            al.close().unwrap();
        }
        _ => panic!("Expected Android"),
    }
}
