mod error;
mod raw;
mod validate;

pub use error::MappingError;
pub use validate::MappingEntry;

use log::debug;
use std::{io::Write, path::Path};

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

/// Append new mapping entries to the YAML file without reordering or modifying
/// existing entries.
pub fn append_mapping_entries(
    mapping_path: &Path,
    new_entries: &[MappingEntry],
) -> Result<(), MappingError> {
    assert!(!mapping_path.as_os_str().is_empty());
    if new_entries.is_empty() {
        return Ok(());
    }

    let path_str = mapping_path.display().to_string();
    if let Some(parent) = mapping_path.parent() {
        std::fs::create_dir_all(parent).map_err(|source| MappingError::Io {
            path: path_str.clone(),
            source,
        })?;
    }

    let file_already_exists_and_not_empty = match std::fs::metadata(mapping_path) {
        Ok(meta) => meta.len() > 0,
        Err(err) if err.kind() == std::io::ErrorKind::NotFound => false,
        Err(source) => {
            return Err(MappingError::Io {
                path: path_str.clone(),
                source,
            });
        }
    };
    let mut file = std::fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(mapping_path)
        .map_err(|source| MappingError::Io {
            path: path_str.clone(),
            source,
        })?;

    let appended = {
        let data = serialize_entries_yaml(new_entries)?;
        if file_already_exists_and_not_empty {
            format!("\n{}", data)
        } else {
            data
        }
    };
    file.write_all(appended.as_bytes())
        .map_err(|source| MappingError::Io {
            path: path_str.clone(),
            source,
        })?;
    file.flush().map_err(|source| MappingError::Io {
        path: path_str,
        source,
    })?;

    Ok(())
}

fn serialize_entries_yaml(entries: &[MappingEntry]) -> Result<String, MappingError> {
    let mut chunks = Vec::with_capacity(entries.len());

    for entry in entries {
        let mut lines = Vec::with_capacity(3);
        lines.push(format!("- id: {}", entry.id()));
        lines.push(format!("  path: {}", yaml_double_quoted(entry.path()))); // quoted just for double check
        if let Some(description) = entry.description() {
            lines.push(format!(
                "  description: {}",
                yaml_double_quoted(description)
            ));
        }
        chunks.push(lines.join("\n"));
    }

    Ok(format!("{}\n", chunks.join("\n\n")))
}

fn yaml_double_quoted(value: &str) -> String {
    let mut out = String::with_capacity(value.len() + 2);
    out.push('"');
    for ch in value.chars() {
        match ch {
            '\\' => out.push_str("\\\\"),
            '"' => out.push_str("\\\""),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            _ => out.push(ch),
        }
    }
    out.push('"');
    out
}
