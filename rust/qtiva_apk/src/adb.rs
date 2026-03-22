use log::debug;
use std::{
    collections::BTreeMap,
    path::{Path, PathBuf},
    process::Command,
};

use crate::{error::ApkError, tools::AndroidTools};

/// A single ADB command to be executed by the C++ daemon.
#[derive(Debug, Clone, PartialEq, Eq)]
struct AdbCommand {
    executable: PathBuf,
    args: Vec<String>,
}

impl AdbCommand {
    fn new(adb: &Path, device: &str) -> Self {
        let mut args = Vec::new();
        if !device.is_empty() {
            args.push("-s".into());
            args.push(device.into());
        }
        AdbCommand {
            executable: adb.into(),
            args,
        }
    }

    fn arg(mut self, a: impl Into<String>) -> Self {
        self.args.push(a.into());
        self
    }
}

/// Parsed APK metadata from `aapt2 dump xmltree`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ApkBadging {
    package: String,
    activity: String,
    lib_name: String,
}

impl ApkBadging {
    pub fn parse(tools: &AndroidTools, apk_path: &Path) -> Result<Self, ApkError> {
        debug!("  aapt2 dump xmltree {}", apk_path.display());
        let output = Command::new(tools.aapt2())
            .arg("dump")
            .arg("xmltree")
            .arg(apk_path)
            .arg("--file")
            .arg("AndroidManifest.xml")
            .output()
            .map_err(|e| ApkError::Io {
                path: tools.aapt2().to_path_buf(),
                source: e,
            })?;

        if !output.status.success() {
            let stderr = String::from_utf8_lossy(&output.stderr).to_string();
            return Err(ApkError::AdbFailed {
                command: "aapt2 dump xmltree".into(),
                stderr,
            });
        }

        let stdout = String::from_utf8_lossy(&output.stdout);

        let package = parse_package(&stdout).ok_or_else(|| ApkError::BadgingParseFailed {
            reason: "could not find 'package' attribute in manifest".into(),
        })?;

        let activity =
            parse_main_activity(&stdout).ok_or_else(|| ApkError::BadgingParseFailed {
                reason: "could not find main activity in manifest".into(),
            })?;

        let lib_name = parse_lib_name(&stdout).ok_or_else(|| ApkError::BadgingParseFailed {
            reason: "could not find 'android.app.lib_name' meta-data in manifest".into(),
        })?;

        debug!(
            "  Package: {}, Activity: {}, lib_name: {}",
            package, activity, lib_name
        );
        Ok(Self {
            package,
            activity,
            lib_name,
        })
    }

    #[inline]
    pub fn package(&self) -> &str {
        &self.package
    }
    #[inline]
    pub fn activity(&self) -> &str {
        &self.activity
    }
    #[inline]
    pub fn lib_name(&self) -> &str {
        &self.lib_name
    }
}

// ==========================================================================
// xmltree parsing helpers
// ==========================================================================

/// Extract `package` attribute from the `E: manifest` element.
fn parse_package(output: &str) -> Option<String> {
    for line in output.lines() {
        let trimmed = line.trim();
        // Looks for: `A: package="com.example.app" (Raw: "...")`
        if let Some(rest) = trimmed.strip_prefix("A: package=\"") {
            return rest.split('"').next().map(String::from);
        }
    }
    None
}

fn parse_main_activity(output: &str) -> Option<String> {
    let mut in_activity = false;
    for line in output.lines() {
        let trimmed = line.trim();
        // Finds the first `E: activity` element and returns its `android:name` attribute.
        if trimmed.starts_with("E: activity") {
            in_activity = true;
            continue;
        }
        if in_activity {
            if trimmed.contains(":name(") {
                return extract_first_quoted_value(trimmed);
            }
            // If we hit a new element at the same or higher level, stop
            if trimmed.starts_with("E: ") {
                in_activity = false;
            }
        }
    }
    None
}

/// Extract the value of `android.app.lib_name` meta-data.
fn parse_lib_name(output: &str) -> Option<String> {
    let mut found_lib_name_meta = false;
    for line in output.lines() {
        let trimmed = line.trim();
        // Looks for a `meta-data` element where `android:name="android.app.lib_name"` ...
        if trimmed.contains("\"android.app.lib_name\"") {
            found_lib_name_meta = true;
            continue;
        }
        if found_lib_name_meta {
            // ... then reads the `android:value` from the next attribute line.
            if trimmed.contains(":value(") {
                return extract_first_quoted_value(trimmed);
            }
            // Moved past the meta-data element
            if trimmed.starts_with("E: ") {
                found_lib_name_meta = false;
            }
        }
    }
    None
}

/// Extract the first quoted string after `="` in a line.
///
/// Example: `A: ...name(0x01010003)="com.example.App" (Raw: "...")` -> `"com.example.App"`
fn extract_first_quoted_value(line: &str) -> Option<String> {
    let start = line.find("=\"")? + 2;
    let rest = &line[start..];
    let end = rest.find('"')?;
    Some(rest[..end].to_string())
}

// ==========================================================================
// AndroidLaunchInfo
// ==========================================================================

/// Everything C++ needs to install and start an Android app.
#[derive(Debug)]
pub struct AndroidLaunchInfo {
    /// ADB command: `adb [-s device] install <apk>`
    install_command: AdbCommand,
    /// ADB command: `adb [-s device] forward tcp:{port} localabstract:{name}`
    forward_command: AdbCommand,
    /// ADB command: `adb [-s device] shell am start -n {package}/{activity} [--es ...]`
    start_command: AdbCommand,
    /// ADB command: `adb [-s device] shell pm uninstall {package}`
    uninstall_command: AdbCommand,
    /// RO-address for daemon <-> agent communication.
    ro_address: String,
}

impl AndroidLaunchInfo {
    /// Build all ADB commands needed to install and launch the app.
    pub fn build(
        tools: &AndroidTools,
        device: &str,
        signed_apk: &Path,
        badging: &ApkBadging,
        app_id: &str,
        run_index: u64,
        adb_port: u16,
        launch_mode: &str,
    ) -> Self {
        let abstract_name = format!("qtiva_app_{app_id}_{run_index}");
        let local_name = format!("qtiva_local_{app_id}_{run_index}");
        let ro_address = format!("local:qtiva_app_{app_id}_{run_index}");

        // Uninstall
        let uninstall_command = AdbCommand::new(tools.adb(), device)
            .arg("shell")
            .arg("pm")
            .arg("uninstall")
            .arg(&badging.package);

        // Install
        let install_command = AdbCommand::new(tools.adb(), device)
            .arg("install")
            .arg(signed_apk.display().to_string());

        // Forward
        let forward_command = AdbCommand::new(tools.adb(), device)
            .arg("forward")
            .arg(format!("tcp:{adb_port}"))
            .arg(format!("localabstract:{abstract_name}"));

        // Start with intent extras for agent env
        let mut start_command = AdbCommand::new(tools.adb(), device)
            .arg("shell")
            .arg("am")
            .arg("start")
            .arg("-n")
            .arg(format!("{}/{}", badging.package, badging.activity));

        let mut agent_env: BTreeMap<String, String> = BTreeMap::new();
        agent_env.insert("QTIVA_LAUNCH_MODE".into(), launch_mode.into());
        agent_env.insert("QTIVA_APP_ID".into(), app_id.into());
        agent_env.insert("QTIVA_ADB_ABSTRACT_NAME".into(), abstract_name);
        agent_env.insert("QTIVA_ADB_LOCAL_NAME".into(), local_name);

        // Add intent extras: --es KEY VALUE for each agent env var
        for (key, value) in &agent_env {
            start_command = start_command
                .arg("--es")
                .arg(key.clone())
                .arg(value.clone());
        }

        Self {
            install_command,
            forward_command,
            start_command,
            uninstall_command,
            ro_address,
        }
    }

    #[inline]
    pub fn ro_address(&self) -> &str {
        &self.ro_address
    }
}

// ==========================================================================
// Device resolution
// ==========================================================================

/// Determine which device to use.
pub fn resolve_device(tools: &AndroidTools, device_hint: &str) -> Result<String, ApkError> {
    // If `device_hint` is non-empty, return it as-is
    if !device_hint.is_empty() {
        return Ok(device_hint.to_string());
    }
    // Otherwise, run `adb devices` and require exactly one connected device
    let devices = list_devices(tools)?;
    match devices.len() {
        0 => Err(ApkError::NoDevices),
        1 => {
            debug!("Auto-detected device: {}", devices[0]);
            Ok(devices[0].clone())
        }
        _ => Err(ApkError::MultipleDevices { devices }),
    }
}

/// Run `adb devices` and parse the output to get serial numbers.
fn list_devices(tools: &AndroidTools) -> Result<Vec<String>, ApkError> {
    let output = Command::new(tools.adb())
        .arg("devices")
        .output()
        .map_err(|e| ApkError::Io {
            path: tools.adb().to_path_buf(),
            source: e,
        })?;

    if !output.status.success() {
        let stderr = String::from_utf8_lossy(&output.stderr).to_string();
        return Err(ApkError::AdbFailed {
            command: "adb devices".into(),
            stderr,
        });
    }

    let stdout = String::from_utf8_lossy(&output.stdout);
    let mut devices = Vec::new();
    for line in stdout.lines().skip(1) {
        // Format: "serial\tdevice" or "serial\toffline"
        let line = line.trim();
        if line.is_empty() {
            continue;
        }
        let parts: Vec<&str> = line.split('\t').collect();
        if parts.len() >= 2 && parts[1] == "device" {
            devices.push(parts[0].to_string());
        }
    }
    Ok(devices)
}

#[cfg(test)]
mod tests {
    use super::*;

    // === xmltree parsing ===

    const QT5_XMLTREE: &str = r#"
  E: manifest (line=2)
    A: package="com.qtiva.test.qtquick_app" (Raw: "com.qtiva.test.qtquick_app")
      E: application (line=22)
          E: activity (line=28)
            A: http://schemas.android.com/apk/res/android:name(0x01010003)="org.qtproject.qt5.android.bindings.QtActivity" (Raw: "org.qtproject.qt5.android.bindings.QtActivity")
              E: intent-filter (line=35)
                  E: action (line=36)
                    A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.intent.action.MAIN" (Raw: "android.intent.action.MAIN")
              E: meta-data (line=41)
                A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.app.lib_name" (Raw: "android.app.lib_name")
                A: http://schemas.android.com/apk/res/android:value(0x01010024)="qtquick_app" (Raw: "qtquick_app")
"#;

    const QT6_XMLTREE: &str = r#"
  E: manifest (line=2)
    A: package="org.qtproject.example.qtwidgets_app" (Raw: "org.qtproject.example.qtwidgets_app")
      E: application (line=22)
          E: activity (line=30)
            A: http://schemas.android.com/apk/res/android:name(0x01010003)="org.qtproject.qt.android.bindings.QtActivity" (Raw: "org.qtproject.qt.android.bindings.QtActivity")
              E: intent-filter (line=37)
                  E: action (line=38)
                    A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.intent.action.MAIN" (Raw: "android.intent.action.MAIN")
              E: meta-data (line=43)
                A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.app.lib_name" (Raw: "android.app.lib_name")
                A: http://schemas.android.com/apk/res/android:value(0x01010024)="qtwidgets_app" (Raw: "qtwidgets_app")
"#;

    #[test]
    fn parse_package_qt5() {
        assert_eq!(
            parse_package(QT5_XMLTREE),
            Some("com.qtiva.test.qtquick_app".into())
        );
    }

    #[test]
    fn parse_package_qt6() {
        assert_eq!(
            parse_package(QT6_XMLTREE),
            Some("org.qtproject.example.qtwidgets_app".into())
        );
    }

    #[test]
    fn parse_activity_qt5() {
        assert_eq!(
            parse_main_activity(QT5_XMLTREE),
            Some("org.qtproject.qt5.android.bindings.QtActivity".into())
        );
    }

    #[test]
    fn parse_activity_qt6() {
        assert_eq!(
            parse_main_activity(QT6_XMLTREE),
            Some("org.qtproject.qt.android.bindings.QtActivity".into())
        );
    }

    #[test]
    fn parse_lib_name_qt5() {
        assert_eq!(parse_lib_name(QT5_XMLTREE), Some("qtquick_app".into()));
    }

    #[test]
    fn parse_lib_name_qt6() {
        assert_eq!(parse_lib_name(QT6_XMLTREE), Some("qtwidgets_app".into()));
    }

    #[test]
    fn parse_package_missing() {
        assert_eq!(parse_package("some random text"), None);
    }

    #[test]
    fn parse_lib_name_missing() {
        let output = "E: manifest\n  A: package=\"com.test\"\n";
        assert_eq!(parse_lib_name(output), None);
    }

    // === AdbCommand ===

    #[test]
    fn adb_command_with_device() {
        let cmd = AdbCommand::new(Path::new("/sdk/platform-tools/adb"), "emulator-5554")
            .arg("install")
            .arg("/tmp/app.apk");
        assert_eq!(
            cmd.args,
            vec!["-s", "emulator-5554", "install", "/tmp/app.apk"]
        );
    }

    #[test]
    fn adb_command_no_device() {
        let cmd = AdbCommand::new(Path::new("adb"), "").arg("devices");
        assert_eq!(cmd.args, vec!["devices"]);
    }
}
