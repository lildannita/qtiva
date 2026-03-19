use std::path::PathBuf;
use thiserror::Error;

#[derive(Debug, Error)]
pub enum SessionError {
    #[error("Config error: {0}")]
    Config(#[from] qtiva_config::ConfigError),

    #[error("Mapping error: {0}")]
    Mapping(#[from] qtiva_mapping::MappingError),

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

    // === CLI arguments ===
    #[error("Usage: qtiva <config_path> --record[-<name>] | --playback[-<name>]")]
    Usage,

    #[error("Cannot specify both --record and --playback")]
    ConflictingModes,

    #[error("No config path provided")]
    NoConfigPath,

    #[error("No mode specified (--record or --playback)")]
    NoMode,

    #[error("Unknown argument: {0}")]
    UnknownArgument(String),
}
