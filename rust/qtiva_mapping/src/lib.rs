mod error;
mod raw;
mod validate;

pub use error::MappingError;
pub use validate::MappingEntry;

use log::debug;
use std::path::Path;

/// Parse and validate a YAML mapping file at the given path.
///
/// Returns a validated list of mapping entries, or an error if the file
/// cannot be read, contains invalid YAML, or fails validation.
pub fn parse_and_validate_mapping(mapping_path: &Path) -> Result<Vec<MappingEntry>, MappingError> {
    if mapping_path.as_os_str().is_empty() {
        return Err(MappingError::EmptyPath);
    }

    let path_str = mapping_path.display().to_string();
    debug!("Parsing mapping: {}", path_str);

    let content = std::fs::read_to_string(mapping_path).map_err(|e| MappingError::Io {
        path: path_str.clone(),
        source: e,
    })?;

    parse_and_validate_mapping_str(&content, &path_str)
}

/// Parse and validate a YAML mapping from a string.
///
/// `file_path` is used only for error messages and does not need to be a real path.
pub fn parse_and_validate_mapping_str(
    yaml: &str,
    file_path: &str,
) -> Result<Vec<MappingEntry>, MappingError> {
    let raw: Vec<raw::RawMappingEntry> =
        serde_yaml::from_str(yaml).map_err(|e| MappingError::Yaml {
            path: file_path.into(),
            source: e,
        })?;

    validate::validate_entries(raw, file_path)
}
