mod error;

use std::path::Path;

pub use error::ConfigError;
use log::debug;

/// Validated and resolved project configuration.
#[derive(Default)]
pub struct ValidatedConfig {
    project_name: String,
    app_ids: Vec<String>,
}

impl ValidatedConfig {
    #[inline]
    pub fn project_name(&self) -> &str {
        &self.project_name
    }
    #[inline]
    pub fn app_count(&self) -> usize {
        self.app_ids.len()
    }
    #[inline]
    pub fn app_id_at(&self, index: usize) -> &str {
        &self.app_ids[index]
    }
}

/// Parse and validate a YAML configuration file.
pub fn parse_and_validate_config(yaml_path: &Path) -> Result<ValidatedConfig, ConfigError> {
    if yaml_path.as_os_str().is_empty() {
        return Err(ConfigError::EmptyPath);
    }

    debug!("Parsing config: {}", yaml_path.display());

    Ok(ValidatedConfig {
        project_name: format!("stub_from_{}", yaml_path.display()),
        app_ids: Vec::new(),
    })
}
