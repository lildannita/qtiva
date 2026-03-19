use std::collections::BTreeMap;
use std::path::PathBuf;
use std::time::Duration;

use crate::constants::TextIndexBehavior;
use qtiva_common::Platform;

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
