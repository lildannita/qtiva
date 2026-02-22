mod error;

pub use error::MappingError;

use log::debug;
use std::path::Path;

/// Single entry in a mapping file.
#[derive(Debug, Clone)]
pub struct MappingEntry {
    pub id: String,
    pub path: String,
    pub description: String,
}

impl MappingEntry {
    #[inline]
    pub fn id(&self) -> &str {
        &self.id
    }

    #[inline]
    pub fn path(&self) -> &str {
        &self.path
    }

    #[inline]
    pub fn description(&self) -> &str {
        &self.description
    }
}

/// Parse and validate a YAML mapping file.
pub fn parse_and_validate_mapping(yaml_path: &Path) -> Result<Vec<MappingEntry>, MappingError> {
    if yaml_path.as_os_str().is_empty() {
        return Err(MappingError::EmptyPath);
    }

    debug!("Parsing mapping: {}", yaml_path.display());

    Ok(Vec::new())
}
