use serde::Deserialize;
use std::collections::BTreeMap;

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawConfig {
    pub project: String,
    #[serde(default)]
    pub env: BTreeMap<String, String>,
    pub apps: BTreeMap<String, RawApp>,
}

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
    // TODO.later: нужно сделать возможным установку `qt_libs` на более верхнем уровне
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
}
