use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::time::Duration;

use crate::constants::TextIndexBehavior;
use qtiva_common::Platform;

/// Fully resolved and validated project configuration.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ValidatedConfig {
    pub project_name: String,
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
    mapping: PathBuf,
    profiles: BTreeMap<String, ValidatedProfile>,
    run_count: u64,
}

impl ValidatedApp {
    pub fn new(mapping: PathBuf, profiles: BTreeMap<String, ValidatedProfile>) -> Self {
        Self {
            mapping,
            profiles,
            run_count: 0,
        }
    }

    pub fn register_app_run(&mut self) -> Result<(), &'static str> {
        self.run_count = self.run_count.checked_add(1).ok_or("run_count overflow")?;
        Ok(())
    }

    #[inline]
    pub fn mapping(&self) -> &Path {
        &self.mapping
    }
    #[inline]
    pub fn profiles(&self) -> &BTreeMap<String, ValidatedProfile> {
        &self.profiles
    }
    #[inline]
    pub fn run_count(&self) -> u64 {
        self.run_count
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
    pub target_platform: Option<Platform>,
    pub screenshot_dir: Option<PathBuf>,
    pub scripts: Vec<PathBuf>,
}
