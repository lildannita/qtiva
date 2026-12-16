use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::time::Duration;

use crate::constants::TextIndexBehavior;
use qtiva_common::{IntentExtra, Platform};

/// Fully resolved and validated project configuration.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedConfig {
    pub project_name: String,
    /// When `true`, the pack's Qt library directory is used as a last-resort
    /// fallback for missing Qt dependencies. Default: `false`.
    pub unsafe_pack_libs_fallback: bool,
    pub apps: BTreeMap<String, ValidatedApp>,
    pub record_profiles: BTreeMap<String, ValidatedRecordProfile>,
    pub playback_profiles: BTreeMap<String, ValidatedPlaybackProfile>,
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
    pub qt_libs: Option<PathBuf>,
}

/// Android-specific profile data.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct AndroidProfile {
    pub apk: PathBuf,
    pub architecture: String,
    pub device: String,
    pub intent_extras: Vec<IntentExtra>,
    /// Path to the directory with Qt shared libraries used to build the APK.
    pub qt_libs: PathBuf,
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
}

/// Resolved application entry.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedApp {
    mapping: PathBuf,
    profiles: BTreeMap<String, ValidatedProfile>,
}

impl ValidatedApp {
    pub fn new(mapping: PathBuf, profiles: BTreeMap<String, ValidatedProfile>) -> Self {
        Self { mapping, profiles }
    }

    #[inline]
    pub fn mapping(&self) -> &Path {
        &self.mapping
    }
    #[inline]
    pub fn profiles(&self) -> &BTreeMap<String, ValidatedProfile> {
        &self.profiles
    }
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
    pub text_index_behavior: TextIndexBehavior,
    pub generate_cycles: bool,
    pub cycle_min_count: u32,
    pub platform_in_launch: bool,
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
    pub step_delay: Duration,
    pub target_platform: Option<Platform>,
    pub screenshot_dir: Option<PathBuf>,
    pub scripts: Vec<PathBuf>,
}
