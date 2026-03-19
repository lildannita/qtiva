use serde::{de::Error as _, Deserialize, Deserializer};
use strum::{AsRefStr, EnumIter, IntoEnumIterator};

/// The operational mode + profile name.
#[derive(Debug, Clone, PartialEq, Eq, AsRefStr)]
pub enum LaunchMode {
    #[strum(serialize = "record")]
    Record(String),
    #[strum(serialize = "playback")]
    Playback(String),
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
    /// Try to match an exact platform name.
    fn from_str_exact(s: &str) -> Option<Self> {
        Platform::iter().find(|p| p.as_ref() == s)
    }

    /// Serde helper: deserialize from an exact platform name string.
    pub fn deserialize_platform<'de, D>(de: D) -> Result<Platform, D::Error>
    where
        D: Deserializer<'de>,
    {
        let s = String::deserialize(de)?;
        Self::from_str_exact(&s).ok_or_else(|| {
            let known: Vec<String> = Platform::iter().map(|p| p.as_ref().to_owned()).collect();
            D::Error::custom(format!(
                "unknown platform '{}' (expected one of: {})",
                s,
                known.join(", ")
            ))
        })
    }

    /// Serde helper: deserialize option from an exact platform name string.
    pub fn deserialize_opt_platform<'de, D>(de: D) -> Result<Option<Platform>, D::Error>
    where
        D: Deserializer<'de>,
    {
        let opt = Option::<String>::deserialize(de)?;
        match opt {
            None => Ok(None),
            Some(s) => Self::from_str_exact(&s).map(Some).ok_or_else(|| {
                let known: Vec<String> = Platform::iter().map(|p| p.as_ref().to_owned()).collect();
                D::Error::custom(format!(
                    "unknown platform '{}' (expected one of: {})",
                    s,
                    known.join(", ")
                ))
            }),
        }
    }

    /// Public iterator over all known platforms.
    pub fn all() -> impl Iterator<Item = Self> {
        Self::iter()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn from_str_exact_known() {
        assert_eq!(Platform::from_str_exact("linux"), Some(Platform::Linux));
        assert_eq!(Platform::from_str_exact("macos"), Some(Platform::MacOS));
        assert_eq!(Platform::from_str_exact("windows"), Some(Platform::Windows));
        assert_eq!(Platform::from_str_exact("android"), Some(Platform::Android));
    }

    #[test]
    fn from_str_exact_unknown() {
        assert_eq!(Platform::from_str_exact("ios"), None);
        assert_eq!(Platform::from_str_exact("Linux"), None);
        assert_eq!(Platform::from_str_exact("linux-debug"), None);
        assert_eq!(Platform::from_str_exact(""), None);
    }
}
