mod args;
mod error;

use std::{collections::BTreeMap, fs, path::Path};

use crate::{args::ParsedArgs, error::SessionError};
use qtiva_common::LaunchMode;
use qtiva_config::{
    ValidatedApp, ValidatedConfig, ValidatedPlaybackProfile, ValidatedRecordProfile,
};
use qtiva_mapping::{MappingEntry, MappingError};

/// The selected mode profile.
pub enum SessionProfile {
    Record(ValidatedRecordProfile),
    Playback(ValidatedPlaybackProfile),
}

/// Fully resolved project context.
pub struct Session {
    project_name: String,
    mode: LaunchMode,
    profile: SessionProfile,
    apps: BTreeMap<String, ValidatedApp>,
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

        // Extract and deeply validate the selected profile
        let profile = extract_profile(&mode, &config, config_dir)?;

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
            project_name: config.project_name,
            mode,
            profile,
            apps: config.apps,
            mappings,
        })
    }
}

// Profile extraction and deep path validation.
fn extract_profile(
    mode: &LaunchMode,
    config: &ValidatedConfig,
    config_dir: &Path,
) -> Result<SessionProfile, SessionError> {
    match mode {
        LaunchMode::Record(name) => {
            let mut profile = config
                .record_profiles
                .get(name)
                .ok_or_else(|| SessionError::ProfileNotFound {
                    mode: mode.as_ref().to_string(),
                    profile: name.clone(),
                })?
                .clone();

            resolve_path(&mut profile.output_dir, config_dir);
            ensure_dir(&profile.output_dir)?;

            Ok(SessionProfile::Record(profile))
        }
        LaunchMode::Playback(name) => {
            let mut profile = config
                .playback_profiles
                .get(name)
                .ok_or_else(|| SessionError::ProfileNotFound {
                    mode: mode.as_ref().to_string(),
                    profile: name.clone(),
                })?
                .clone();

            for script in &mut profile.scripts {
                resolve_path(script, config_dir);
                if !script.is_file() {
                    return Err(SessionError::ScriptNotFound(script.clone()));
                }
            }

            if let Some(ref mut dir) = profile.screenshot_dir {
                resolve_path(dir, config_dir);
                ensure_dir(dir)?;
            }

            Ok(SessionProfile::Playback(profile))
        }
    }
}

/// If `path` is relative, join it with `base` in place.
fn resolve_path(path: &mut std::path::PathBuf, base: &Path) {
    if path.is_relative() {
        *path = base.join(&*path);
    }
}

/// Create directory (and parents) if it does not exist.
fn ensure_dir(path: &Path) -> Result<(), SessionError> {
    if !path.exists() {
        fs::create_dir_all(path).map_err(|e| SessionError::DirCreation {
            path: path.to_path_buf(),
            source: e,
        })?;
    }
    Ok(())
}
