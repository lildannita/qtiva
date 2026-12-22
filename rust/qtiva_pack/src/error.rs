use std::path::PathBuf;
use thiserror::Error;

#[derive(Debug, Error)]
pub enum PackError {
    #[error(
        "No packs directory found (set QTIVA_PACKS_DIR or install packs to a system location)"
    )]
    NoPacksDir,

    #[error("QTIVA_PACKS_DIR is not a directory: '{path}'")]
    PacksDirEnvInvalid { path: PathBuf },

    #[error("No qtiva packs found in directories: {0}")]
    NoPacksFound(String),

    #[error("Failed to read packs directory '{path}': {source}")]
    PacksDirReadFailed {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Failed to read manifest '{path}': {source}")]
    ManifestReadFailed {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Failed to parse manifest '{path}': {source}")]
    ManifestParseFailed {
        path: PathBuf,
        source: toml::de::Error,
    },
}
