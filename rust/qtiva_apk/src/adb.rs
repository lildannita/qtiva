use log::debug;
use std::{
    path::Path,
    process::Command,
    sync::{
        atomic::{AtomicBool, Ordering},
        Arc,
    },
};

use crate::{error::ApkError, tools::AndroidTools};
use qtiva_common::{Arch, IntentExtra};

// ==========================================================================
// ApkBadging
// ==========================================================================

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
// AndroidLaunch
// ==========================================================================

#[derive(Debug, Clone)]
pub struct AndroidLaunch {
    tools: AndroidTools,
    package: String,
    device: String,
    port: u16,
    // Shared by the clones: C++ closes the app through its own copy
    is_running: Arc<AtomicBool>,
}

impl AndroidLaunch {
    /// Execute the full Android launch pipeline.
    pub fn launch(
        tools: &AndroidTools,
        device: &str,
        apk: &Path,
        abi: Arch,
        badging: &ApkBadging,
        app_id: &str,
        abstract_name: &str,
        next_port: &mut u16,
        launch_mode: &str,
        extra_am_args: &[IntentExtra],
    ) -> Result<Self, ApkError> {
        // Step 1: Allocate ADB port (with retry on busy)
        let port = allocate_adb_port(tools, device, abstract_name, next_port)?;

        // Step 2: Uninstall previous version (ignore errors - may not be installed)
        let _ = adb_uninstall(tools, device, badging.package());

        // Step 3: Install repacked APK. Only `abi` has the agent, without --abi the device
        // may prefer another one
        debug!("  adb install --abi {} {}", abi.as_ref(), apk.display());
        run_adb_command(
            tools.adb(),
            device,
            &["install", "--abi", abi.as_ref(), &apk.display().to_string()],
            "adb install",
        )?;

        // Step 4: Start activity with intent extras
        let component = format!("{}/{}", badging.package, badging.activity);
        debug!("  adb shell am start -n {}", component);
        let mut args = vec![
            "shell".to_string(),
            "am".to_string(),
            "start".to_string(),
            "-n".to_string(),
            component,
        ];

        // Intent extras for the agent
        let extras = [
            ("QTIVA_LAUNCH_MODE", launch_mode.to_string()),
            ("QTIVA_APP_ID", app_id.to_string()),
            ("QTIVA_IPC_SERVER_NAME", abstract_name.to_string()),
        ];
        for (key, value) in &extras {
            args.push("--es".to_string());
            args.push(key.to_string());
            args.push(value.clone());
        }

        // User-specified intent extras from config
        for extra in extra_am_args {
            args.push(extra.am_flag());
            args.push(extra.name().to_string());
            args.push(extra.am_value());
        }

        let args_refs: Vec<&str> = args.iter().map(|s| s.as_str()).collect();
        run_adb_command(tools.adb(), device, &args_refs, "adb shell am start")?;

        Ok(Self {
            tools: tools.clone(),
            package: badging.package().into(),
            device: device.into(),
            port,
            is_running: Arc::new(AtomicBool::new(true)),
        })
    }

    /// Close an Android application.
    pub fn close(&self) -> Result<(), ApkError> {
        debug!("Closing Android app: {} (port {})", self.package, self.port);

        // Step 1: Force stop application
        debug!("  adb shell am force-stop {}", self.package);
        let _ = run_adb_command(
            self.tools.adb(),
            &self.device,
            &["shell", "am", "force-stop", &self.package],
            "adb shell am force-stop",
        );

        // Step 2: Uninstall APK
        let _ = adb_uninstall(&self.tools, &self.device, &self.package);

        // Step 3: Remove port forward
        debug!("  adb forward --remove tcp:{}", self.port);
        let _ = run_adb_command(
            self.tools.adb(),
            &self.device,
            &["forward", "--remove", &format!("tcp:{}", self.port)],
            "adb forward --remove",
        );

        self.is_running.store(false, Ordering::Relaxed);
        Ok(())
    }

    /// Whether this launch has not been closed yet.
    pub fn is_running(&self) -> bool {
        self.is_running.load(Ordering::Relaxed)
    }

    #[inline]
    pub fn package(&self) -> &str {
        &self.package
    }

    #[inline]
    pub fn device(&self) -> &str {
        &self.device
    }

    #[inline]
    /// TCP port on host for ADB-forwarded IPC connection.
    pub fn port(&self) -> u16 {
        self.port
    }
}

// ==========================================================================
// ADB helpers
// ==========================================================================

/// Run an ADB command with optional device selector.
fn run_adb_command(
    adb: &Path,
    device: &str,
    args: &[&str],
    command_name: &str,
) -> Result<(), ApkError> {
    let mut cmd = Command::new(adb);
    if !device.is_empty() {
        cmd.arg("-s").arg(device);
    }
    for arg in args {
        cmd.arg(arg);
    }

    let output = cmd.output().map_err(|e| ApkError::Io {
        path: adb.to_path_buf(),
        source: e,
    })?;

    if !output.status.success() {
        let stderr = String::from_utf8_lossy(&output.stderr).to_string();
        return Err(ApkError::AdbFailed {
            command: command_name.into(),
            stderr,
        });
    }

    Ok(())
}

/// Try to allocate an ADB port, retrying on busy ports.
fn allocate_adb_port(
    tools: &AndroidTools,
    device: &str,
    abstract_name: &str,
    next_port: &mut u16,
) -> Result<u16, ApkError> {
    loop {
        let port = *next_port;
        *next_port = next_port.checked_add(1).ok_or(ApkError::AdbPortExhausted)?;

        match run_adb_command(
            tools.adb(),
            device,
            &[
                "forward",
                &format!("tcp:{port}"),
                &format!("localabstract:{abstract_name}"),
            ],
            "adb forward",
        ) {
            Ok(()) => return Ok(port),
            Err(_) => {
                debug!("  Port {} busy, trying next", port);
                continue;
            }
        }
    }
}

/// Uninstall an Android application.
pub fn adb_uninstall(tools: &AndroidTools, device: &str, package: &str) -> Result<(), ApkError> {
    debug!("  adb shell pm uninstall {}", package);
    run_adb_command(
        tools.adb(),
        device,
        &["shell", "pm", "uninstall", package],
        "adb shell pm uninstall",
    )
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
    A: package="com.qtiva.test.quick_app" (Raw: "com.qtiva.test.quick_app")
      E: application (line=22)
          E: activity (line=28)
            A: http://schemas.android.com/apk/res/android:name(0x01010003)="org.qtproject.qt5.android.bindings.QtActivity" (Raw: "org.qtproject.qt5.android.bindings.QtActivity")
              E: intent-filter (line=35)
                  E: action (line=36)
                    A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.intent.action.MAIN" (Raw: "android.intent.action.MAIN")
              E: meta-data (line=41)
                A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.app.lib_name" (Raw: "android.app.lib_name")
                A: http://schemas.android.com/apk/res/android:value(0x01010024)="quick_app" (Raw: "quick_app")
"#;

    const QT6_XMLTREE: &str = r#"
  E: manifest (line=2)
    A: package="org.qtproject.example.widgets_app" (Raw: "org.qtproject.example.widgets_app")
      E: application (line=22)
          E: activity (line=30)
            A: http://schemas.android.com/apk/res/android:name(0x01010003)="org.qtproject.qt.android.bindings.QtActivity" (Raw: "org.qtproject.qt.android.bindings.QtActivity")
              E: intent-filter (line=37)
                  E: action (line=38)
                    A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.intent.action.MAIN" (Raw: "android.intent.action.MAIN")
              E: meta-data (line=43)
                A: http://schemas.android.com/apk/res/android:name(0x01010003)="android.app.lib_name" (Raw: "android.app.lib_name")
                A: http://schemas.android.com/apk/res/android:value(0x01010024)="widgets_app" (Raw: "widgets_app")
"#;

    #[test]
    fn parse_package_qt5() {
        assert_eq!(
            parse_package(QT5_XMLTREE),
            Some("com.qtiva.test.quick_app".into())
        );
    }

    #[test]
    fn parse_package_qt6() {
        assert_eq!(
            parse_package(QT6_XMLTREE),
            Some("org.qtproject.example.widgets_app".into())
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
        assert_eq!(parse_lib_name(QT5_XMLTREE), Some("quick_app".into()));
    }

    #[test]
    fn parse_lib_name_qt6() {
        assert_eq!(parse_lib_name(QT6_XMLTREE), Some("widgets_app".into()));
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
}
