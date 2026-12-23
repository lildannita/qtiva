mod constants;
mod duration;
mod env_subst;
mod error;
mod raw;
mod resolve;
mod schema;
mod script_template;
mod validated;

use log::debug;
use std::{
    collections::BTreeMap,
    path::{Path, PathBuf},
};

pub use constants::TextIndexBehavior;
pub use env_subst::{RUN_TMP_DIR, SCRIPT_TMP_DIR};
pub use error::ConfigError;
pub use schema::{SCHEMA_EN, SCHEMA_RU};
pub use script_template::{parse_index_spec, IndexSpec};
pub use validated::{
    AndroidProfile, DesktopProfile, ProfileKind, ValidatedApp, ValidatedConfig,
    ValidatedPlaybackProfile, ValidatedProfile, ValidatedRecordProfile,
};

/// Parse and validate a YAML configuration file
pub fn parse_and_validate_config(config_path: &Path) -> Result<ValidatedConfig, ConfigError> {
    if config_path.as_os_str().is_empty() {
        return Err(ConfigError::EmptyPath);
    }
    debug!("Parsing config: {}", config_path.display());
    let dotenv = parse_dot_env_content(config_path)?;
    let content = std::fs::read_to_string(config_path)?;
    parse_and_validate_str(&content, &dotenv)
}

/// Mapping paths of all apps, relative ones are not joined with the config directory.
/// Profiles do not affect them and are skipped: their variables may be unset here.
pub fn parse_mapping_paths(config_path: &Path) -> Result<Vec<PathBuf>, ConfigError> {
    if config_path.as_os_str().is_empty() {
        return Err(ConfigError::EmptyPath);
    }
    let dotenv = parse_dot_env_content(config_path)?;
    let content = std::fs::read_to_string(config_path)?;
    resolve::resolve_mapping_paths(&serde_yaml::from_str(&content)?, &dotenv)
}

/// Parse and validate a YAML configuration from a string (with pre-parsed dotenv values)
pub fn parse_and_validate_str(
    yaml: &str,
    dotenv: &BTreeMap<String, String>,
) -> Result<ValidatedConfig, ConfigError> {
    let raw: raw::RawConfig = serde_yaml::from_str(yaml)?;
    resolve::resolve(raw, dotenv)
}

/// Read and parse content from .env file (file is located in the same directory as the config)
fn parse_dot_env_content(config_path: &Path) -> Result<BTreeMap<String, String>, ConfigError> {
    let dir = config_path
        .parent()
        .ok_or_else(|| ConfigError::NoParentDir(config_path.display().to_string()))?;
    let env_path = dir.join(".env");

    if !env_path.is_file() {
        return Ok(BTreeMap::new());
    }

    let mut map = BTreeMap::new();
    for item in dotenvy::from_path_iter(&env_path)? {
        let (k, v) = item?;
        map.insert(k, v);
    }
    Ok(map)
}
