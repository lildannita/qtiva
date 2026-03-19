use serde::{de::Error as _, Deserialize, Deserializer};
use std::time::Duration;
use strum::{AsRefStr, EnumIter, IntoEnumIterator};

use crate::ConfigError;

/// Default script template for record profiles.
pub fn default_script_template() -> String {
    "test_{date}_{index:03}.js".to_string()
}
/// Default indent width for record profiles.
pub fn default_indent_width() -> u32 {
    4
}
/// Default block comment min count for record profiles.
pub fn default_block_comment_min_count() -> u32 {
    0
}
/// Default duplicate mouse event setting for record profiles.
pub fn default_duplicate_mouse_event() -> bool {
    false
}
/// Default text index behavior for record profiles.
pub fn default_text_index_behavior() -> TextIndexBehavior {
    TextIndexBehavior::OnlyIndex
}
/// Default generate cycles setting for record profiles.
pub fn default_generate_cycles() -> bool {
    false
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
            "only_index" => Ok(Self::OnlyIndex),
            "only_text" => Ok(Self::OnlyText),
            "text_index" => Ok(Self::TextIndex),
            _ => Err(ConfigError::InvalidFieldValue {
                field: "text_index_behavior".into(),
                value: s.into(),
                expected: "only_index, only_text, or text_index".into(),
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

/// Known target platform.
#[derive(Debug, Clone, Copy, PartialEq, Eq, EnumIter, AsRefStr)]
pub enum Platform {
    #[strum(serialize = "linux")]
    Linux,
    #[strum(serialize = "macos")]
    MacOS,
    #[strum(serialize = "windows")]
    Windows,
    #[strum(serialize = "android")]
    Android,
}

impl Platform {
    pub(crate) fn parse(app_id: &str, profile: &str) -> Result<Self, ConfigError> {
        for platform in Platform::iter() {
            let prefix = platform.as_ref();

            if profile == prefix {
                return Ok(platform);
            }

            if let Some(rest) = profile.strip_prefix(prefix) {
                if !rest.starts_with('-') {
                    continue;
                }
                if rest == "-" {
                    return Err(ConfigError::EmptyProfileSuffix {
                        app_id: app_id.into(),
                        profile: profile.into(),
                    });
                }
                return Ok(platform);
            }
        }

        Err(ConfigError::UnknownProfilePlatform {
            app_id: app_id.into(),
            profile: profile.into(),
        })
    }

    pub fn deserialize_platform<'de, D>(de: D) -> Result<Platform, D::Error>
    where
        D: Deserializer<'de>,
    {
        let s = String::deserialize(de)?;
        Self::parse("<none>", &s).map_err(D::Error::custom)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn text_index_behavior_parse() {
        assert_eq!(
            TextIndexBehavior::parse("only_index").unwrap(),
            TextIndexBehavior::OnlyIndex
        );
        assert_eq!(
            TextIndexBehavior::parse("only_text").unwrap(),
            TextIndexBehavior::OnlyText
        );
        assert_eq!(
            TextIndexBehavior::parse("text_index").unwrap(),
            TextIndexBehavior::TextIndex
        );
        assert!(TextIndexBehavior::parse("invalid").is_err());
    }
}
