mod env_subst;
mod error;
mod raw;
mod resolve;
mod validated;

use log::debug;
use std::{collections::BTreeMap, path::Path};

pub use error::ConfigError;
pub use validated::{
    AndroidProfile, DesktopProfile, Platform, ProfileKind, ValidatedApp, ValidatedConfig,
    ValidatedProfile,
};

/// Parse and validate a YAML configuration file
pub fn parse_and_validate_config(yaml_path: &Path) -> Result<ValidatedConfig, ConfigError> {
    if yaml_path.as_os_str().is_empty() {
        return Err(ConfigError::EmptyPath);
    }
    debug!("Parsing config: {}", yaml_path.display());
    let dotenv = parse_dot_env_content(yaml_path)?;
    let content = std::fs::read_to_string(yaml_path)?;
    parse_and_validate_str(&content, &dotenv)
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
fn parse_dot_env_content(yaml_path: &Path) -> Result<BTreeMap<String, String>, ConfigError> {
    let dir = yaml_path
        .parent()
        .ok_or_else(|| ConfigError::NoParentDir(yaml_path.display().to_string()))?;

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
