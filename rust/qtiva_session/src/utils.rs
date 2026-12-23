use std::{fs, path::Path};

use crate::error::SessionError;

/// Create directory (and parents) if it does not exist.
pub(crate) fn ensure_dir(path: &Path) -> Result<(), SessionError> {
    if !path.exists() {
        fs::create_dir_all(path).map_err(|e| SessionError::DirCreation {
            path: path.to_path_buf(),
            source: e,
        })?;
    } else if !path.is_dir() {
        return Err(SessionError::IsNotDir(path.into()));
    }
    Ok(())
}
