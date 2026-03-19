mod args;
mod error;

use std::{collections::BTreeMap, path::Path};

use crate::{args::ParsedArgs, error::SessionError};
use qtiva_common::LaunchMode;
use qtiva_config::ValidatedConfig;
use qtiva_mapping::{MappingEntry, MappingError};

/// Fully resolved project context
pub struct Session {
    mode: LaunchMode,
    config: ValidatedConfig,
    mappings: BTreeMap<String, Vec<MappingEntry>>,
}

impl Session {
    pub fn new(args: &[String]) -> Result<Self, SessionError> {
        let parsed_args = ParsedArgs::parse(args)?;

        let mode = parsed_args.mode;
        let config_path = Path::new(&parsed_args.config_path);
        let config_dir = config_path
            .parent()
            .ok_or_else(|| SessionError::NoParentDir(config_path.display().to_string()))?;

        let config = qtiva_config::parse_and_validate_config(config_path)?;

        // Parse mappings for each app
        let mut mappings = BTreeMap::new();
        let is_playback = matches!(mode, LaunchMode::Playback(_));
        for (app_id, app) in &config.apps {
            let mapping_path = if app.mapping.is_relative() {
                config_dir.join(&app.mapping)
            } else {
                app.mapping.clone()
            };
            let entries = if mapping_path.is_file() {
                qtiva_mapping::parse_and_validate_mapping(&mapping_path)?
            } else if is_playback {
                // In playback mode, missing mapping file is an error
                return Err(SessionError::Mapping(MappingError::Io {
                    path: mapping_path.display().to_string(),
                    source: std::io::Error::new(
                        std::io::ErrorKind::NotFound,
                        format!("mapping file not found: {}", mapping_path.display()),
                    ),
                }));
            } else {
                Vec::new()
            };
            mappings.insert(app_id.clone(), entries);
        }

        Ok(Self {
            mode,
            config,
            mappings,
        })
    }
}
