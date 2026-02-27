use std::collections::BTreeMap;
use std::path::PathBuf;
use std::time::Duration;

use crate::{constants::TextIndexBehavior, ConfigError};

// ==========================================================================
// CLI types
// ==========================================================================

/// The operational mode parsed from CLI arguments.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum LaunchMode {
    Record(String),
    Playback(String),
}

/// Parsed CLI arguments: config path + launch mode.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ParsedArgs {
    pub config_path: String,
    pub mode: LaunchMode,
}

// ==========================================================================
// Platform (TODO: перенести в constants)
// ==========================================================================

/// Known target platform.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Platform {
    Linux,
    MacOS,
    Windows,
    Android,
}

impl Platform {
    fn parse_one(
        app_id: &str,
        profile: &str,
        prefix: &str,
        platform: Self,
    ) -> Option<Result<Self, ConfigError>> {
        if profile == prefix {
            return Some(Ok(platform));
        }
        if profile.starts_with(prefix) {
            let rest = &profile[prefix.len()..];
            if !rest.starts_with('-') {
                return None;
            }
            if rest.len() == 1 {
                return Some(Err(ConfigError::EmptyProfileSuffix {
                    app_id: app_id.into(),
                    profile: profile.into(),
                }));
            }
            return Some(Ok(platform));
        }
        None
    }

    pub(crate) fn parse(app_id: &str, profile: &str) -> Result<Self, ConfigError> {
        const PLATFORMS: [(&str, Platform); 4] = [
            ("linux", Platform::Linux),
            ("macos", Platform::MacOS),
            ("windows", Platform::Windows),
            ("android", Platform::Android),
        ];
        for (prefix, platform) in PLATFORMS {
            if let Some(r) = Self::parse_one(app_id, profile, prefix, platform) {
                return r;
            }
        }
        Err(ConfigError::UnknownProfilePlatform {
            app_id: app_id.into(),
            profile: profile.into(),
        })
    }
}

// ==========================================================================
// App profiles
// ==========================================================================

/// Desktop-specific profile data.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DesktopProfile {
    pub path: PathBuf,
    pub working_dir: Option<PathBuf>,
    pub args: Vec<String>,
    pub env: BTreeMap<String, String>,
}

/// Android-specific profile data.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct AndroidProfile {
    pub apk: PathBuf,
    pub architecture: String,
    pub device: String,
}

/// Platform-specific profile data.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ProfileKind {
    Desktop(DesktopProfile),
    Android(AndroidProfile),
}

/// Resolved platform profile.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedProfile {
    pub platform: Platform,
    pub kind: ProfileKind,
    pub qt_libs: Option<PathBuf>,
}

/// Resolved application entry.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedApp {
    pub id: String,
    pub mapping: PathBuf,
    pub profiles: BTreeMap<String, ValidatedProfile>,
}

// ==========================================================================
// Record
// ==========================================================================

/// Validated record profile.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedRecordProfile {
    pub output_dir: PathBuf,
    pub script_template: String,
    pub indent_width: u32,
    pub block_comment_min_count: u32,
    pub duplicate_mouse_event: bool,
    pub text_index_behavior: TextIndexBehavior,
    pub generate_cycles: bool,
    pub cycle_min_count: u32,
}

// ==========================================================================
// Playback
// ==========================================================================

/// Validated playback profile.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedPlaybackProfile {
    pub timeout: Duration,
    pub show_elapsed: bool,
    pub show_app_log: bool,
    pub screenshot_dir: Option<PathBuf>,
    pub scripts: Vec<PathBuf>,
}

// ==========================================================================
// Full project context
// ==========================================================================

/// Fully resolved and validated project configuration.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedConfig {
    pub project_name: String,
    pub apps: Vec<ValidatedApp>,
    pub record_profiles: BTreeMap<String, ValidatedRecordProfile>,
    pub playback_profiles: BTreeMap<String, ValidatedPlaybackProfile>,
}

/// Fully resolved project context: config + mappings + selected mode.
#[derive(Debug, Clone)]
pub struct ProjectContext {
    pub config: ValidatedConfig,
    pub mode: LaunchMode,
    pub mappings: BTreeMap<String, Vec<qtiva_mapping::MappingEntry>>,
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ok_profiles() {
        assert_eq!(Platform::parse("app", "linux").unwrap(), Platform::Linux);
        assert_eq!(Platform::parse("app", "macos").unwrap(), Platform::MacOS);
        assert_eq!(
            Platform::parse("app", "windows").unwrap(),
            Platform::Windows
        );
        assert_eq!(
            Platform::parse("app", "android").unwrap(),
            Platform::Android
        );
    }

    #[test]
    fn ok_profiles_with_suffix() {
        assert_eq!(
            Platform::parse("app", "linux-x86_64").unwrap(),
            Platform::Linux
        );
        assert_eq!(
            Platform::parse("app", "macos-arm64").unwrap(),
            Platform::MacOS
        );
        assert_eq!(
            Platform::parse("app", "windows-msvc").unwrap(),
            Platform::Windows
        );
        assert_eq!(
            Platform::parse("app", "android-ndk25").unwrap(),
            Platform::Android
        );
    }

    #[test]
    fn err_empty_suffix_after_dash() {
        let err = Platform::parse("app", "linux-").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::EmptyProfileSuffix { ref app_id, ref profile }
            if app_id == "app" && profile == "linux-"
        ));

        let err = Platform::parse("app", "macos-").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::EmptyProfileSuffix { ref app_id, ref profile }
            if app_id == "app" && profile == "macos-"
        ));

        let err = Platform::parse("app", "windows-").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::EmptyProfileSuffix { ref app_id, ref profile }
            if app_id == "app" && profile == "windows-"
        ));

        let err = Platform::parse("app", "android-").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::EmptyProfileSuffix { ref app_id, ref profile }
            if app_id == "app" && profile == "android-"
        ));
    }

    #[test]
    fn err_unknown_when_no_dash_separator() {
        for name in ["linuxx86_64", "macosarm64", "windowsmsvc", "androidndk"] {
            let err = Platform::parse("app", name).unwrap_err();
            assert!(matches!(
                err,
                ConfigError::UnknownProfilePlatform { ref app_id, ref profile }
                if app_id == "app" && profile == name
            ));
        }
    }

    #[test]
    fn err_unknown_for_completely_unknown_platform() {
        let err = Platform::parse("app", "ios").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::UnknownProfilePlatform { ref app_id, ref profile }
            if app_id == "app" && profile == "ios"
        ));

        let err = Platform::parse("app", "freebsd-x86_64").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::UnknownProfilePlatform { ref app_id, ref profile }
            if app_id == "app" && profile == "freebsd-x86_64"
        ));
    }
}
