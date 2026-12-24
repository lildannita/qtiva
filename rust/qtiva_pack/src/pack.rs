use log::debug;
use std::{
    collections::BTreeSet,
    path::{Path, PathBuf},
};

use crate::{error::PackError, manifest::PackManifest};
use qtiva_common::{Arch, Platform, QtVersion, QTIVA_AGENT_LIB_FOR_ANDROID, QTIVA_AGENT_LIB_NAME};

/// Environment variable for custom packs directory.
pub const PACKS_DIR_ENV: &str = "QTIVA_PACKS_DIR";

/// Information about a discovered pack.
#[derive(Debug, Clone)]
pub struct PackInfo {
    /// Absolute path to the pack directory.
    pub path: PathBuf,
    /// Parsed manifest.
    pub manifest: PackManifest,
}

impl PackInfo {
    /// Path to the agent shared library inside the pack.
    pub fn agent_lib_path(&self) -> PathBuf {
        let agent_dir = self.path.join("agent");
        match self.manifest.pack.platform {
            Platform::Linux => agent_dir.join(format!("lib{QTIVA_AGENT_LIB_NAME}.so")),
            Platform::MacOS => agent_dir.join(format!("lib{QTIVA_AGENT_LIB_NAME}.dylib")),
            Platform::Windows => agent_dir.join(format!("lib{QTIVA_AGENT_LIB_NAME}.dll")),
            Platform::Android => agent_dir.join(QTIVA_AGENT_LIB_FOR_ANDROID),
        }
    }

    /// Path to the Qt runtime dependencies directory inside the pack.
    pub fn qt_deps_dir(&self) -> PathBuf {
        self.path.join("lib")
    }

    /// Load all packs from a specific directories.
    pub fn find_all_packs() -> Result<Vec<Self>, PackError> {
        let packs_dirs = find_packs_dirs()?;
        let mut packs = Vec::new();

        for packs_dir in &packs_dirs {
            let entries =
                std::fs::read_dir(packs_dir).map_err(|e| PackError::PacksDirReadFailed {
                    path: packs_dir.into(),
                    source: e,
                })?;

            for entry in entries {
                let entry = match entry {
                    Ok(e) => e,
                    Err(_) => continue,
                };
                let entry_path = entry.path();
                if !entry_path.is_dir() {
                    continue;
                }
                let manifest_path = entry_path.join("manifest.toml");
                if !manifest_path.is_file() {
                    continue;
                }

                let manifest = PackManifest::read(&manifest_path)?;
                debug!(
                    "Discovered pack: {} ({})",
                    manifest.pack.id,
                    entry_path.display()
                );
                packs.push(PackInfo {
                    path: entry_path,
                    manifest,
                });
            }
        }

        if packs.is_empty() {
            let joined = packs_dirs
                .iter()
                .map(|p| p.display().to_string())
                .collect::<Vec<_>>()
                .join(", ");
            return Err(PackError::NoPacksFound(joined));
        }
        Ok(packs)
    }

    /// Select a pack from a pre-loaded set matching the given criteria.
    pub fn select_pack<'a>(
        packs: &'a [PackInfo],
        platform: Platform,
        arch: Arch,
        qt: &QtVersion,
    ) -> Option<&'a PackInfo> {
        packs.iter().find(|p| {
            p.manifest.pack.platform == platform
                && p.manifest.pack.arch == arch.as_ref()
                && p.manifest.pack.qt_major == qt.major()
                && p.manifest.pack.qt_minor == qt.minor()
        })
    }

    /// Qt versions of the packs for `platform`.
    pub fn qt_versions(packs: &[PackInfo], platform: Platform) -> String {
        let versions: BTreeSet<_> = packs
            .iter()
            .map(|p| &p.manifest.pack)
            .filter(|p| p.platform == platform)
            .map(|p| (p.qt_major, p.qt_minor))
            .collect();
        versions
            .iter()
            .map(|(major, minor)| format!("{major}.{minor}"))
            .collect::<Vec<_>>()
            .join(", ")
    }
}

/// Find the candidates of packs root directories.
fn find_packs_dirs() -> Result<Vec<PathBuf>, PackError> {
    // 1. Environment variable - exclusive
    if let Some(dir) = std::env::var_os(PACKS_DIR_ENV) {
        let path = PathBuf::from(dir);
        if path.is_dir() {
            debug!("Packs dir from {PACKS_DIR_ENV}: {}", path.display());
            return Ok(vec![path]);
        }
        return Err(PackError::PacksDirEnvInvalid { path });
    }

    // 2. <program>/../packs (build tree, Conan package) - exclusive
    match std::env::current_exe().and_then(|exe| exe.canonicalize()) {
        Ok(exe) => {
            if let Some(root) = exe.parent().and_then(Path::parent) {
                let path = root.join("packs");
                if path.is_dir() {
                    debug!("Packs dir next to the program: {}", path.display());
                    return Ok(vec![path]);
                }
            }
        }
        Err(e) => debug!("Failed to get the program path: {e}"),
    }

    // 3. System-specific standard locations
    let system_packs_dir = system_packs_dirs();
    if system_packs_dir.is_empty() {
        Err(PackError::NoPacksDir)
    } else {
        Ok(system_packs_dir)
    }
}

/// Return the list of system-specific standard packs directories.
fn system_packs_dir_candidates() -> Vec<PathBuf> {
    let mut dirs = Vec::new();

    fn push_qtiva_packs(dirs: &mut Vec<PathBuf>, base: impl AsRef<Path>) {
        dirs.push(base.as_ref().join("qtiva").join("packs"));
    }

    #[cfg(target_os = "linux")]
    {
        push_qtiva_packs(&mut dirs, "/usr/local/share");
        push_qtiva_packs(&mut dirs, "/usr/share");
    }

    #[cfg(target_os = "macos")]
    {
        if let Some(home) = std::env::var_os("HOME") {
            push_qtiva_packs(
                &mut dirs,
                PathBuf::from(home).join("Library/Application Support"),
            );
        }
        push_qtiva_packs(&mut dirs, "/Library/Application Support");
    }

    #[cfg(target_os = "windows")]
    {
        if let Some(local) = std::env::var_os("LOCALAPPDATA") {
            push_qtiva_packs(&mut dirs, local);
        }
        if let Some(program_data) = std::env::var_os("ProgramData") {
            push_qtiva_packs(&mut dirs, program_data);
        }
    }

    dirs
}

fn system_packs_dirs() -> Vec<PathBuf> {
    system_packs_dir_candidates()
        .into_iter()
        .filter(|p| p.is_dir())
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn system_dirs_candidates_not_empty() {
        // On any supported platform, system_packs_dirs should return at least one candidate
        let dirs = system_packs_dir_candidates();
        // We can't assert is_dir() (they likely don't exist in test env),
        // but the list should be non-empty on Linux/macOS/Windows.
        #[cfg(any(target_os = "linux", target_os = "macos", target_os = "windows"))]
        assert!(!dirs.is_empty());
    }

    #[test]
    fn invalid_env_dir_is_an_error_with_the_path() {
        let missing = std::env::temp_dir().join("qtiva_no_such_packs_dir");
        std::env::set_var(PACKS_DIR_ENV, &missing);
        let result = find_packs_dirs();
        std::env::remove_var(PACKS_DIR_ENV);

        assert!(matches!(result, Err(PackError::PacksDirEnvInvalid { path }) if path == missing));
    }
}
