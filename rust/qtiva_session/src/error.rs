use std::path::PathBuf;
use thiserror::Error;

#[derive(Debug, Error)]
pub enum SessionError {
    #[error("Config error: {0}")]
    Config(#[from] qtiva_config::ConfigError),

    #[error("Mapping error: {0}")]
    Mapping(#[from] qtiva_mapping::MappingError),

    #[error("Platform error: {0}")]
    Platform(#[from] qtiva_platform::PlatformError),

    #[error("Pack error: {0}")]
    Pack(#[from] qtiva_pack::PackError),

    #[error("APK error: {0}")]
    Apk(#[from] qtiva_apk::ApkError),

    #[error("Record generation error: {0}")]
    Record(#[from] qtiva_recorder::RecordError),

    #[error("Failed to determine parent directory for config path '{0}'")]
    NoParentDir(String),

    #[error("{mode} profile '{profile}' not found in configuration")]
    ProfileNotFound { mode: String, profile: String },

    #[error("Script not found: {0}")]
    ScriptNotFound(PathBuf),

    #[error("Failed to create directory '{path}': {source}")]
    DirCreation {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Is not a directory: '{0}'")]
    IsNotDir(PathBuf),

    #[error("Failed to write file '{path}': {source}")]
    FileWrite {
        path: PathBuf,
        source: std::io::Error,
    },

    // === Launch ===
    #[error("Application '{0}' not found in configuration")]
    AppNotFound(String),

    #[error("No matching profile for app '{app_id}' on platform '{platform}' (hint: {hint:?})")]
    ProfileResolveError {
        app_id: String,
        platform: String,
        hint: Option<String>,
    },

    #[error("Run counter overflow (u16 exhausted)")]
    RunCountOverflow,

    // === CLI arguments ===
    #[error(
        "Usage: qtiva <config_path> --record[-<name>] | --playback[-<name>] [--script <path>]... [--keep-tmp] | --setup-editor [--lang ru|en] | --update-ids [--check], or qtiva --version"
    )]
    Usage,

    #[error("Cannot specify both --record and --playback")]
    ConflictingModes,

    #[error("No config path provided")]
    NoConfigPath,

    #[error("No mode specified (--record or --playback)")]
    NoMode,

    #[error("Unknown argument: {0}")]
    UnknownArgument(String),

    #[error("--script is for --playback only")]
    ScriptsInRecord,
}
