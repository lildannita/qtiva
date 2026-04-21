mod android_intent;
mod utils;

pub use android_intent::{IntentExtra, IntentExtraType, IntentExtraValue};
pub use utils::quoted_str;

use serde::{de::Error as _, Deserialize, Deserializer};
use strum::{AsRefStr, EnumIter, IntoEnumIterator};

/// Base library name
pub const QTIVA_AGENT_LIB_NAME: &str = "qtiva-agent";
/// Full Android shared library filename
pub const QTIVA_AGENT_LIB_FOR_ANDROID: &str = "libqtiva-agent.so";

/// Format the IPC server name used for daemon <-> agent communication.
pub fn ipc_server_name(app_id: &str, run_index: u16) -> String {
    format!("qtiva_app_{app_id}_{run_index}")
}

/// Qt version extracted from binary dependencies.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct QtVersion {
    major: u32,
    minor: u32,
}

impl QtVersion {
    #[inline]
    pub const fn new(major: u32, minor: u32) -> QtVersion {
        Self { major, minor }
    }

    #[inline]
    pub const fn major(&self) -> u32 {
        self.major
    }

    #[inline]
    pub const fn minor(&self) -> u32 {
        self.minor
    }
}

impl std::fmt::Display for QtVersion {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "{}.{}", self.major, self.minor)
    }
}

/// The operational mode + profile name.
#[derive(Debug, Clone, PartialEq, Eq, AsRefStr)]
pub enum LaunchMode {
    #[strum(serialize = "record")]
    Record(String),
    #[strum(serialize = "playback")]
    Playback(String),
}

/// CPU architecture.
#[derive(Debug, Clone, Copy, PartialEq, Eq, AsRefStr, EnumIter)]
pub enum Arch {
    // Desktop + Android (shared)
    #[strum(serialize = "x86_64")]
    X86_64,
    // Desktop only
    #[strum(serialize = "arm64")]
    Arm64,
    // Android only
    #[strum(serialize = "arm64-v8a")]
    Arm64V8a,
}

impl Arch {
    /// True if this architecture is valid for Android targets.
    pub fn is_android(&self) -> bool {
        matches!(self, Arch::X86_64 | Arch::Arm64V8a)
    }

    /// True if this architecture is valid for desktop targets.
    pub fn is_desktop(&self) -> bool {
        matches!(self, Arch::X86_64 | Arch::Arm64)
    }

    /// Parse from any arch string.
    pub fn from_str_exact(s: &str) -> Option<Self> {
        Arch::iter().find(|a| a.as_ref() == s)
    }

    /// Parse from an Android ABI string.
    pub fn from_android_abi(s: &str) -> Option<Self> {
        let arch = Self::from_str_exact(s)?;
        if arch.is_android() {
            Some(arch)
        } else {
            None
        }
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

    /// Detect the host platform at compile time.
    #[inline]
    pub fn host() -> Self {
        #[cfg(target_os = "linux")]
        {
            Platform::Linux
        }
        #[cfg(target_os = "macos")]
        {
            Platform::MacOS
        }
        #[cfg(target_os = "windows")]
        {
            Platform::Windows
        }
    }

    pub fn from_profile(profile: &str) -> Option<(Self, Option<String>)> {
        for platform in Self::iter() {
            let prefix = platform.as_ref();

            if profile == prefix {
                return Some((platform, None));
            }

            if let Some(rest) = profile.strip_prefix(prefix) {
                if !rest.starts_with('-') {
                    continue;
                }
                return Some((platform, Some(rest.to_string())));
            }
        }
        return None;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ipc_server_name_format() {
        assert_eq!(ipc_server_name("main_app", 0), "qtiva_app_main_app_0");
        assert_eq!(ipc_server_name("sender", 3), "qtiva_app_sender_3");
    }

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

    #[test]
    fn qt_version_accessors() {
        let v = QtVersion::new(6, 8);
        assert_eq!(v.major(), 6);
        assert_eq!(v.minor(), 8);
    }

    #[test]
    fn qt_version_display() {
        assert_eq!(QtVersion::new(5, 15).to_string(), "5.15");
        assert_eq!(QtVersion::new(6, 8).to_string(), "6.8");
    }

    // === Arch ===

    #[test]
    fn arch_from_str_exact() {
        assert_eq!(Arch::from_str_exact("x86_64"), Some(Arch::X86_64));
        assert_eq!(Arch::from_str_exact("arm64"), Some(Arch::Arm64));
        assert_eq!(Arch::from_str_exact("arm64-v8a"), Some(Arch::Arm64V8a));
        assert_eq!(Arch::from_str_exact("armeabi-v7a"), None);
        assert_eq!(Arch::from_str_exact(""), None);
    }

    #[test]
    fn arch_from_android_abi() {
        assert_eq!(Arch::from_android_abi("arm64-v8a"), Some(Arch::Arm64V8a));
        assert_eq!(Arch::from_android_abi("x86_64"), Some(Arch::X86_64));
        // "arm64" is desktop-only, not a valid Android ABI
        assert_eq!(Arch::from_android_abi("arm64"), None);
    }

    #[test]
    fn arch_is_android() {
        assert!(Arch::X86_64.is_android());
        assert!(Arch::Arm64V8a.is_android());
        assert!(!Arch::Arm64.is_android());
    }

    #[test]
    fn arch_is_desktop() {
        assert!(Arch::X86_64.is_desktop());
        assert!(Arch::Arm64.is_desktop());
        assert!(!Arch::Arm64V8a.is_desktop());
    }

    #[test]
    fn arch_as_ref() {
        assert_eq!(Arch::X86_64.as_ref(), "x86_64");
        assert_eq!(Arch::Arm64.as_ref(), "arm64");
        assert_eq!(Arch::Arm64V8a.as_ref(), "arm64-v8a");
    }
}
