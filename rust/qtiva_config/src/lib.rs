mod args;
mod constants;
mod duration;
mod env_subst;
mod error;
mod raw;
mod resolve;
mod validated;

use log::debug;
use qtiva_common::LaunchMode;
use std::{collections::BTreeMap, path::Path};

pub use args::parse_args;
pub use constants::TextIndexBehavior;
pub use error::ConfigError;
pub use qtiva_mapping::MappingError;
pub use validated::{
    AndroidProfile, DesktopProfile, ParsedArgs, ProfileKind, ProjectContext, ValidatedApp,
    ValidatedConfig, ValidatedPlaybackProfile, ValidatedProfile, ValidatedRecordProfile,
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

/// Load the full project: parse CLI args, parse config, parse mappings.
pub fn load_project(args: &[String]) -> Result<ProjectContext, ConfigError> {
    let parsed_args = parse_args(args)?;
    let yaml_path = Path::new(&parsed_args.config_path);

    let config = parse_and_validate_config(yaml_path)?;

    // Resolve the config file's directory for relative mapping paths
    let config_dir = yaml_path
        .parent()
        .ok_or_else(|| ConfigError::NoParentDir(yaml_path.display().to_string()))?;

    let is_playback = matches!(parsed_args.mode, LaunchMode::Playback(_));

    // Parse mappings for each app
    let mut mappings = BTreeMap::new();
    for app in &config.apps {
        let mapping_path = if app.mapping.is_relative() {
            config_dir.join(&app.mapping)
        } else {
            app.mapping.clone()
        };

        let entries = if mapping_path.is_file() {
            qtiva_mapping::parse_and_validate_mapping(&mapping_path)?
        } else if is_playback {
            // In playback mode, missing mapping file is an error
            return Err(ConfigError::Mapping(MappingError::Io {
                path: mapping_path.display().to_string(),
                source: std::io::Error::new(
                    std::io::ErrorKind::NotFound,
                    format!("mapping file not found: {}", mapping_path.display()),
                ),
            }));
        } else {
            // In record mode, missing mapping file is OK - will be created
            Vec::new()
        };

        mappings.insert(app.id.clone(), entries);
    }

    Ok(ProjectContext {
        config,
        mode: parsed_args.mode,
        mappings,
    })
}
