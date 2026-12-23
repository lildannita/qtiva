use crate::{
    constants,
    constants::TextIndexBehavior,
    duration::{
        deserialize_duration, deserialize_duration_opt, deserialize_timeout,
        deserialize_timeout_opt,
    },
    script_template::{deserialize_script_template, deserialize_script_template_opt},
};
use qtiva_common::Platform;
use serde::Deserialize;
use std::{collections::BTreeMap, time::Duration};

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawConfig {
    pub project: String,
    #[serde(default)]
    pub unsafe_pack_libs_fallback: bool,
    #[serde(default)]
    pub env: BTreeMap<String, String>,
    pub apps: BTreeMap<String, RawApp>,
    pub record: Option<RawRecordSection>,
    pub playback: Option<RawPlaybackSection>,
}

// ==========================================================================
// Apps section
// ==========================================================================

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawApp {
    pub copy_of: Option<String>,
    pub mapping: Option<String>,
    #[serde(default)]
    pub args: Vec<String>,
    #[serde(default)]
    pub env: BTreeMap<String, String>,
    pub profiles: Option<BTreeMap<String, RawProfile>>,
}

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawProfile {
    pub path: Option<String>,
    pub qt_libs: Option<String>,
    #[serde(default)]
    pub env: BTreeMap<String, String>,

    // Desktop-specific
    pub working_dir: Option<String>,
    // TODO.later: профиль в любом случае может наследовать args от RawApp, но желательно
    // как-то отследить, чтобы для android-профиля не были явно установлены аргументы
    #[serde(default)]
    pub args: Vec<String>,

    // Android-specific
    pub apk: Option<String>,
    pub architecture: Option<String>,
    pub device: Option<String>,
    #[serde(default)]
    pub intent_extras: BTreeMap<String, serde_yaml::Value>,
}

// ==========================================================================
// Record section
// ==========================================================================

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawRecordSection {
    pub output_dir: Option<String>,
    #[serde(
        default = "constants::default_script_template",
        deserialize_with = "deserialize_script_template"
    )]
    pub script_template: String,
    #[serde(default = "constants::default_indent_width")]
    pub indent_width: u32,
    #[serde(
        default = "constants::default_text_index_behavior",
        deserialize_with = "TextIndexBehavior::deserialize_text_index_behavior"
    )]
    pub text_index_behavior: TextIndexBehavior,
    #[serde(default = "constants::default_generate_cycles")]
    pub generate_cycles: bool,
    #[serde(default = "constants::default_cycle_min_count")]
    pub cycle_min_count: u32,
    #[serde(default = "constants::default_platform_in_launch")]
    pub platform_in_launch: bool,
    #[serde(default)]
    pub profiles: BTreeMap<String, RawRecordProfile>,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawRecordProfile {
    pub copy_of: Option<String>,
    pub output_dir: Option<String>,
    #[serde(default, deserialize_with = "deserialize_script_template_opt")]
    pub script_template: Option<String>,
    pub indent_width: Option<u32>,
    #[serde(
        default,
        deserialize_with = "TextIndexBehavior::deserialize_text_index_behavior_opt"
    )]
    pub text_index_behavior: Option<TextIndexBehavior>,
    pub generate_cycles: Option<bool>,
    pub cycle_min_count: Option<u32>,
    pub platform_in_launch: Option<bool>,
}

// ==========================================================================
// Playback section
// ==========================================================================

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawPlaybackSection {
    #[serde(
        default = "constants::default_playback_timeout",
        deserialize_with = "deserialize_timeout"
    )]
    pub timeout: Duration,
    #[serde(default = "constants::default_show_elapsed")]
    pub show_elapsed: bool,
    #[serde(default = "constants::default_show_app_log")]
    pub show_app_log: bool,
    #[serde(
        default = "constants::default_step_delay",
        deserialize_with = "deserialize_duration"
    )]
    pub step_delay: Duration,
    #[serde(default, deserialize_with = "Platform::deserialize_opt_platform")]
    pub target_platform: Option<Platform>,
    pub screenshot_dir: Option<String>,
    #[serde(default)]
    pub scripts: Vec<String>,
    #[serde(default)]
    pub profiles: BTreeMap<String, RawPlaybackProfile>,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawPlaybackProfile {
    pub copy_of: Option<String>,
    #[serde(default, deserialize_with = "deserialize_timeout_opt")]
    pub timeout: Option<Duration>,
    pub show_elapsed: Option<bool>,
    pub show_app_log: Option<bool>,
    #[serde(default, deserialize_with = "deserialize_duration_opt")]
    pub step_delay: Option<Duration>,
    #[serde(default, deserialize_with = "Platform::deserialize_opt_platform")]
    pub target_platform: Option<Platform>,
    pub screenshot_dir: Option<String>,
    #[serde(default)]
    pub scripts: Vec<String>,
}
