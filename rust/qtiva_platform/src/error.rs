use std::path::PathBuf;
use thiserror::Error;

#[derive(Debug, Error)]
pub enum PlatformError {
    // === Binary analysis ===
    #[error("Binary path is empty")]
    EmptyPath,

    #[error("Binary path does not exist: {0}")]
    BinaryNotFound(PathBuf),

    #[error("Failed to read binary '{path}': {source}")]
    Io {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Failed to parse binary '{path}': {reason}")]
    ParseFailed { path: PathBuf, reason: String },

    #[error("Unsupported binary format in '{0}'")]
    UnsupportedFormat(PathBuf),

    #[error("Unknown ELF architecture: e_machine={0}")]
    UnknownElfArch(u16),

    #[error("Unknown Mach-O architecture: cputype={0}")]
    UnknownMachOArch(u32),

    #[error("No Qt dependency found in '{0}'")]
    NoQtDependency(PathBuf),

    // === Pack discovery ===
    #[error(
        "No packs directory found (set QTIVA_PACKS_DIR or install packs to a system location)"
    )]
    NoPacksDir,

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

    #[error("No matching pack found for {platform}-{arch}-qt{qt_major}{qt_minor} (searched in: {searched_dir})")]
    NoMatchingPack {
        platform: String,
        arch: String,
        qt_major: u32,
        qt_minor: u32,
        searched_dir: PathBuf,
    },

    // === Launch command ===
    #[error("Agent library not found in pack: {0}")]
    AgentNotFound(PathBuf),

    #[error("Qt deps directory not found in pack: {0}")]
    QtDepsNotFound(PathBuf),

    #[error("Platform '{0}' is not yet supported for launch command generation")]
    LaunchNotSupported(String),
}
