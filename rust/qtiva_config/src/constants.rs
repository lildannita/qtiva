use serde::{de::Error as _, Deserialize, Deserializer};
use std::time::Duration;

use crate::ConfigError;

/// Default script template for record profiles.
pub fn default_script_template() -> String {
    "test_{date}_{index:03}.js".to_string()
}
/// Default indent width for record profiles.
pub fn default_indent_width() -> u32 {
    4
}
/// Default text index behavior for record profiles.
pub fn default_text_index_behavior() -> TextIndexBehavior {
    TextIndexBehavior::OnlyIndex
}
/// Default generate cycles setting for record profiles.
pub fn default_generate_cycles() -> bool {
    false
}
/// Default platform_in_launch for record profiles.
pub fn default_platform_in_launch() -> bool {
    true
}
/// Default cycle min count for record profiles.
pub fn default_cycle_min_count() -> u32 {
    3
}
/// Default timeout for playback profiles
pub fn default_playback_timeout() -> Duration {
    Duration::from_secs(5)
}
/// Default show_elapsed for playback profiles.
pub fn default_show_elapsed() -> bool {
    false
}
/// Default show_app_log for playback profiles.
pub fn default_show_app_log() -> bool {
    false
}
/// Default step_delay for playback profiles: no pause.
pub fn default_step_delay() -> Duration {
    Duration::ZERO
}

/// Text index behavior for record mode.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Deserialize)]
pub enum TextIndexBehavior {
    OnlyIndex,
    OnlyText,
    TextIndex,
}

impl TextIndexBehavior {
    fn parse(s: &str) -> Result<Self, ConfigError> {
        match s {
            "OnlyIndex" => Ok(Self::OnlyIndex),
            "OnlyText" => Ok(Self::OnlyText),
            "TextIndex" => Ok(Self::TextIndex),
            _ => Err(ConfigError::InvalidFieldValue {
                field: "text_index_behavior".into(),
                value: s.into(),
                expected: "OnlyIndex, OnlyText, or TextIndex".into(),
            }),
        }
    }

    pub(crate) fn deserialize_text_index_behavior<'de, D>(
        de: D,
    ) -> Result<TextIndexBehavior, D::Error>
    where
        D: Deserializer<'de>,
    {
        let s = String::deserialize(de)?;
        Self::parse(&s).map_err(D::Error::custom)
    }

    pub(crate) fn deserialize_text_index_behavior_opt<'de, D>(
        de: D,
    ) -> Result<Option<TextIndexBehavior>, D::Error>
    where
        D: Deserializer<'de>,
    {
        let opt = Option::<String>::deserialize(de)?;
        opt.map(|s| Self::parse(&s).map_err(D::Error::custom))
            .transpose()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn text_index_behavior_parse() {
        assert_eq!(
            TextIndexBehavior::parse("OnlyIndex").unwrap(),
            TextIndexBehavior::OnlyIndex
        );
        assert_eq!(
            TextIndexBehavior::parse("OnlyText").unwrap(),
            TextIndexBehavior::OnlyText
        );
        assert_eq!(
            TextIndexBehavior::parse("TextIndex").unwrap(),
            TextIndexBehavior::TextIndex
        );
        assert!(TextIndexBehavior::parse("invalid").is_err());
    }
}
