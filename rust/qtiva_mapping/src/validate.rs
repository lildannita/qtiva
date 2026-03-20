use crate::{error::MappingError, raw::RawMappingEntry};
use std::collections::HashMap;

/// Maximum allowed length for a mapping id.
const MAX_ID_LEN: usize = 128;

/// Single validated entry in a mapping file.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MappingEntry {
    id: String,
    path: String,
    description: Option<String>,
}

impl MappingEntry {
    #[inline]
    pub fn new(id: String, path: String, description: Option<String>) -> Self {
        MappingEntry {
            id,
            path,
            description,
        }
    }
    #[inline]
    pub fn id(&self) -> &str {
        &self.id
    }
    #[inline]
    pub fn path(&self) -> &str {
        &self.path
    }
    #[inline]
    pub fn description(&self) -> Option<&str> {
        self.description.as_deref()
    }
}

/// Validate a list of raw mapping entries parsed from YAML.
/// Returns a validated `Vec<MappingEntry>` or the first validation error found.
pub(crate) fn validate_entries(
    raw: Vec<RawMappingEntry>,
    file_path: &str,
) -> Result<Vec<MappingEntry>, MappingError> {
    // Track seen ids: id -> entry index
    let mut seen_ids: HashMap<String, usize> = HashMap::with_capacity(raw.len());
    let mut entries = Vec::with_capacity(raw.len());

    for (i, raw_entry) in raw.into_iter().enumerate() {
        let index = i + 1; // 1-based for user-facing messages

        // id: required, non-empty
        let id = raw_entry.id.ok_or_else(|| MappingError::MissingField {
            path: file_path.into(),
            index,
            field: "id",
        })?;

        let id = id.trim().to_string();
        if id.is_empty() {
            return Err(MappingError::MissingField {
                path: file_path.into(),
                index,
                field: "id",
            });
        }

        validate_id(&id, file_path, index)?;

        // Check for duplicate id
        if let Some(&first_index) = seen_ids.get(&id) {
            return Err(MappingError::DuplicateId {
                path: file_path.into(),
                id,
                first: first_index,
                duplicate: index,
            });
        }
        seen_ids.insert(id.clone(), index);

        // Path: required, non-empty
        let path = raw_entry.path.ok_or_else(|| MappingError::MissingField {
            path: file_path.into(),
            index,
            field: "path",
        })?;
        let path = path.trim().to_string();
        if path.is_empty() {
            return Err(MappingError::EmptyEntryPath {
                path: file_path.into(),
                index,
            });
        }
        validate_path(&path, file_path, index)?;

        // Description: optional
        let description: Option<String> = raw_entry
            .description
            .as_deref()
            .filter(|s| !s.trim().is_empty())
            .map(|s| s.to_owned());

        entries.push(MappingEntry::new(id, path, description));
    }

    Ok(entries)
}

/// Validate the id format: `[a-zA-Z_][a-zA-Z0-9_]*`, max 128 chars.
fn validate_id(id: &str, file_path: &str, index: usize) -> Result<(), MappingError> {
    if id.len() > MAX_ID_LEN {
        return Err(MappingError::InvalidId {
            path: file_path.into(),
            index,
            id: id.into(),
        });
    }

    let mut chars = id.chars();

    // First character: [a-zA-Z_]
    match chars.next() {
        Some(c) if c.is_ascii_alphabetic() || c == '_' => {}
        _ => {
            return Err(MappingError::InvalidId {
                path: file_path.into(),
                index,
                id: id.into(),
            });
        }
    }

    // Remaining characters: [a-zA-Z0-9_]
    for c in chars {
        if !c.is_ascii_alphanumeric() && c != '_' {
            return Err(MappingError::InvalidId {
                path: file_path.into(),
                index,
                id: id.into(),
            });
        }
    }

    Ok(())
}

/// Validate the path format: non-empty, no empty segments, no leading/trailing `/`.
fn validate_path(path: &str, file_path: &str, index: usize) -> Result<(), MappingError> {
    // Leading or trailing `/` means an empty segment at start/end
    if path.starts_with('/') || path.ends_with('/') {
        return Err(MappingError::EmptyPathSegment {
            path: file_path.into(),
            index,
            entry_path: path.into(),
        });
    }

    // Check for empty segments (consecutive `/`)
    if path.contains("//") {
        return Err(MappingError::EmptyPathSegment {
            path: file_path.into(),
            index,
            entry_path: path.into(),
        });
    }

    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn valid_ids() {
        assert!(validate_id("login_button", "test", 1).is_ok());
        assert!(validate_id("_private", "test", 1).is_ok());
        assert!(validate_id("a", "test", 1).is_ok());
        assert!(validate_id("_", "test", 1).is_ok());

        let max_id = "a".repeat(128);
        assert!(validate_id(&max_id, "test", 1).is_ok());
    }

    #[test]
    fn invalid_ids() {
        assert!(validate_id("1abc", "test", 1).is_err());
        assert!(validate_id("my-id", "test", 1).is_err());
        assert!(validate_id("my.id", "test", 1).is_err());

        let long_id = "a".repeat(129);
        assert!(validate_id(&long_id, "test", 1).is_err());
    }

    #[test]
    fn valid_paths() {
        assert!(validate_path("MainWin/Button", "test", 1).is_ok());
        assert!(validate_path("Button", "test", 1).is_ok());
        assert!(validate_path("A/B/C/D/E", "test", 1).is_ok());
    }

    #[test]
    fn invalid_paths() {
        assert!(validate_path("/MainWin/Button", "test", 1).is_err());
        assert!(validate_path("MainWin/Button/", "test", 1).is_err());
        assert!(validate_path("MainWin//Button", "test", 1).is_err());
    }
}
