use log::debug;
use std::path::{Path, PathBuf};

use crate::error::ApkError;

/// Environment variable names for Android SDK location.
const SDK_ENV_VARS: &[&str] = &["ANDROID_HOME", "ANDROID_SDK", "ANDROID_SDK_ROOT"];

/// Resolved paths to all external tools required for APK repack.
#[derive(Debug, Clone)]
pub struct AndroidTools {
    adb: PathBuf,
    aapt2: PathBuf,
    zipalign: PathBuf,
    apksigner: PathBuf,
    patchelf: PathBuf,
    debug_keystore: PathBuf,
}

impl AndroidTools {
    /// Discover and validate all required external tools.
    pub fn discover() -> Result<Self, ApkError> {
        let sdk = find_android_sdk()?;
        debug!("Android SDK found: {}", sdk.display());

        let build_tools = find_best_build_tools(&sdk)?;
        debug!("Using build-tools: {}", build_tools.display());

        let adb = sdk.join("platform-tools").join("adb");
        if !adb.is_file() {
            return Err(ApkError::ToolNotFound {
                tool: "adb".into(),
                hint: format!(
                    "expected at {}, install Android SDK platform-tools",
                    adb.display()
                ),
            });
        }

        let aapt2 = build_tools.join("aapt2");
        if !aapt2.is_file() {
            return Err(ApkError::ToolNotFound {
                tool: "aapt2".into(),
                hint: format!("expected at {}", aapt2.display()),
            });
        }

        let zipalign = build_tools.join("zipalign");
        if !zipalign.is_file() {
            return Err(ApkError::ToolNotFound {
                tool: "zipalign".into(),
                hint: format!("expected at {}", zipalign.display()),
            });
        }

        let apksigner = build_tools.join("apksigner");
        if !apksigner.is_file() {
            return Err(ApkError::ToolNotFound {
                tool: "apksigner".into(),
                hint: format!("expected at {}", apksigner.display()),
            });
        }

        let patchelf = find_patchelf()?;
        debug!("patchelf found: {}", patchelf.display());

        let debug_keystore = find_debug_keystore()?;
        debug!("Debug keystore found: {}", debug_keystore.display());

        Ok(AndroidTools {
            adb,
            aapt2,
            zipalign,
            apksigner,
            patchelf,
            debug_keystore,
        })
    }

    #[inline]
    pub fn adb(&self) -> &PathBuf {
        &self.adb
    }
    #[inline]
    pub fn aapt2(&self) -> &PathBuf {
        &self.aapt2
    }
    #[inline]
    pub fn zipalign(&self) -> &PathBuf {
        &self.zipalign
    }
    #[inline]
    pub fn apksigner(&self) -> &PathBuf {
        &self.apksigner
    }
    #[inline]
    pub fn patchelf(&self) -> &PathBuf {
        &self.patchelf
    }
    #[inline]
    pub fn debug_keystore(&self) -> &PathBuf {
        &self.debug_keystore
    }
}

// ==========================================================================
// Android SDK discovery
// ==========================================================================

/// Find the Android SDK directory.
///
/// Priority:
/// 1. `ANDROID_HOME` / `ANDROID_SDK` / `ANDROID_SDK_ROOT` environment variable
/// 2. Standard platform-specific locations
fn find_android_sdk() -> Result<PathBuf, ApkError> {
    // 1. Environment variables
    for var in SDK_ENV_VARS {
        if let Ok(val) = std::env::var(var) {
            let path = PathBuf::from(&val);
            if path.is_dir() {
                debug!("Android SDK from {var}: {}", path.display());
                return Ok(path);
            }
            debug!("{var} is set but not a directory: {val}");
        }
    }

    // 2. Standard locations
    for candidate in sdk_standard_locations() {
        if candidate.is_dir() {
            debug!("Android SDK at standard location: {}", candidate.display());
            return Ok(candidate);
        }
    }

    Err(ApkError::AndroidSdkNotFound)
}

/// Return platform-specific standard Android SDK locations.
fn sdk_standard_locations() -> Vec<PathBuf> {
    let mut locations = Vec::new();

    #[cfg(target_os = "linux")]
    {
        if let Some(home) = std::env::var_os("HOME") {
            let android_dir = PathBuf::from(home).join("Android");
            locations.push(android_dir.join("sdk"));
            locations.push(android_dir.join("Sdk"));
        }
    }

    #[cfg(target_os = "macos")]
    {
        if let Some(home) = std::env::var_os("HOME") {
            let android_dir = PathBuf::from(home).join("Library").join("Android");
            locations.push(android_dir.join("sdk"));
            locations.push(android_dir.join("Sdk"));
        }
    }

    #[cfg(target_os = "windows")]
    {
        if let Some(local) = std::env::var_os("LOCALAPPDATA") {
            let android_dir = PathBuf::from(home).join("Android");
            locations.push(android_dir.join("sdk"));
            locations.push(android_dir.join("Sdk"));
        }
    }

    locations
}

// ==========================================================================
// Build-tools selection
// ==========================================================================

/// Find the highest-version build-tools directory inside the SDK.
fn find_best_build_tools(sdk: &Path) -> Result<PathBuf, ApkError> {
    let build_tools_dir = sdk.join("build-tools");
    if !build_tools_dir.is_dir() {
        return Err(ApkError::NoBuildTools {
            sdk_path: sdk.into(),
        });
    }

    let entries = std::fs::read_dir(&build_tools_dir).map_err(|e| ApkError::Io {
        path: build_tools_dir.clone(),
        source: e,
    })?;

    let mut versions: Vec<(Vec<u32>, PathBuf)> = Vec::new();
    for entry in entries {
        let entry = match entry {
            Ok(e) => e,
            Err(_) => continue,
        };
        let path = entry.path();
        if !path.is_dir() {
            continue;
        }
        let name = match path.file_name().and_then(|n| n.to_str()) {
            Some(n) => n.to_string(),
            None => continue,
        };
        if let Some(parsed) = parse_semver(&name) {
            versions.push((parsed, path));
        }
    }

    if versions.is_empty() {
        return Err(ApkError::NoBuildTools {
            sdk_path: sdk.into(),
        });
    }

    // Sort by version (ascending), take the last (highest)
    versions.sort_by(|a, b| a.0.cmp(&b.0));
    Ok(versions.pop().unwrap().1)
}

/// Parse a version string like `"34.0.0"` into a vector of integers.
fn parse_semver(s: &str) -> Option<Vec<u32>> {
    let parts: Vec<&str> = s.split('.').collect();
    if parts.is_empty() {
        return None;
    }
    let mut nums = Vec::new();
    for p in &parts {
        match p.parse::<u32>() {
            Ok(n) => nums.push(n),
            Err(_) => return None,
        }
    }
    Some(nums)
}

// ==========================================================================
// patchelf discovery
// ==========================================================================

/// Find `patchelf` in PATH.
fn find_patchelf() -> Result<PathBuf, ApkError> {
    which("patchelf").ok_or_else(|| ApkError::ToolNotFound {
        tool: "patchelf".into(),
        hint: "install `patchelf` on your OS".into(),
    })
}

// ==========================================================================
// Debug keystore discovery
// ==========================================================================

/// Find the Android debug keystore.
///
/// Standard location: `~/.android/debug.keystore` (Linux/macOS)
/// or `%USERPROFILE%\.android\debug.keystore` (Windows).
fn find_debug_keystore() -> Result<PathBuf, ApkError> {
    let candidates = debug_keystore_candidates();
    for candidate in &candidates {
        if candidate.is_file() {
            return Ok(candidate.clone());
        }
    }

    let tried = candidates
        .iter()
        .map(|p| p.display().to_string())
        .collect::<Vec<_>>()
        .join(", ");
    Err(ApkError::DebugKeystoreNotFound(tried.into()))
}

/// Return platform-specific debug keystore candidates.
fn debug_keystore_candidates() -> Vec<PathBuf> {
    let mut candidates = Vec::new();

    #[cfg(any(target_os = "linux", target_os = "macos"))]
    {
        if let Some(home) = std::env::var_os("HOME") {
            candidates.push(PathBuf::from(home).join(".android").join("debug.keystore"));
        }
    }

    #[cfg(target_os = "windows")]
    {
        if let Some(profile) = std::env::var_os("USERPROFILE") {
            candidates.push(
                PathBuf::from(profile)
                    .join(".android")
                    .join("debug.keystore"),
            );
        }
    }

    candidates
}

// ==========================================================================
// Helpers
// ==========================================================================

/// Simple `which`-like lookup: find an executable in PATH.
fn which(name: &str) -> Option<PathBuf> {
    let path_var = std::env::var_os("PATH")?;
    for dir in std::env::split_paths(&path_var) {
        let candidate = dir.join(name);
        if candidate.is_file() {
            return Some(candidate);
        }
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_semver_valid() {
        assert_eq!(parse_semver("34.0.0"), Some(vec![34, 0, 0]));
        assert_eq!(parse_semver("35.0.0"), Some(vec![35, 0, 0]));
        assert_eq!(parse_semver("30.0.3"), Some(vec![30, 0, 3]));
    }

    #[test]
    fn parse_semver_invalid() {
        assert_eq!(parse_semver("abc"), None);
        assert_eq!(parse_semver("34.0.0-rc1"), None);
        assert_eq!(parse_semver(""), None);
    }

    #[test]
    fn parse_semver_single() {
        assert_eq!(parse_semver("34"), Some(vec![34]));
    }

    #[test]
    fn sdk_standard_locations_not_empty() {
        // On any supported platform, sdk_standard_locations should return at least one candidate
        let dirs = sdk_standard_locations();
        // We can't assert is_dir() (they likely don't exist in test env),
        // but the list should be non-empty on Linux/macOS/Windows.
        #[cfg(any(target_os = "linux", target_os = "macos", target_os = "windows"))]
        assert!(!dirs.is_empty());
    }

    #[test]
    fn debug_keystore_candidates_not_empty() {
        // On any supported platform, debug_keystore_candidates should return at least one candidate
        let dirs = debug_keystore_candidates();
        #[cfg(any(target_os = "linux", target_os = "macos", target_os = "windows"))]
        assert!(!dirs.is_empty());
    }
}
