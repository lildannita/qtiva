use std::path::{Path, PathBuf};

use qtiva_config::{DesktopProfile, RUN_TMP_DIR, SCRIPT_TMP_DIR};
use tempfile::TempDir;

use crate::{error::SessionError, utils::ensure_dir};

/// Directories behind `${qtiva:run_tmp_dir}` and `${qtiva:script_tmp_dir}`.
/// A directory is created when an app that needs it is launched for the first time.
pub(crate) struct TmpDirs {
    keep: bool,
    root: Option<TempDir>,
    script_name: String,
    script_dir: Option<PathBuf>,
}

impl TmpDirs {
    pub(crate) fn new(keep: bool) -> Self {
        Self {
            keep,
            root: None,
            script_name: "record".into(),
            script_dir: None,
        }
    }

    /// The directory that stays after the session, if it was created.
    pub(crate) fn kept(&self) -> Option<&Path> {
        self.root.as_ref().filter(|_| self.keep).map(TempDir::path)
    }

    pub(crate) fn start_script(&mut self, script: &Path) {
        self.script_name = script
            .file_stem()
            .unwrap_or_default()
            .to_string_lossy()
            .into_owned();
        self.script_dir = None;
    }

    /// Put the paths into the values of a profile.
    pub(crate) fn substitute(&mut self, profile: &mut DesktopProfile) -> Result<(), SessionError> {
        for value in profile.args.iter_mut().chain(profile.env.values_mut()) {
            *value = self.substitute_str(value)?;
        }
        if let Some(dir) = &mut profile.working_dir {
            *dir = self.substitute_str(&dir.to_string_lossy())?.into();
        }
        Ok(())
    }

    fn substitute_str(&mut self, value: &str) -> Result<String, SessionError> {
        let mut result = value.to_string();
        if result.contains(RUN_TMP_DIR) {
            let dir = self.root()?.join("run");
            ensure_dir(&dir)?;
            result = result.replace(RUN_TMP_DIR, &dir.to_string_lossy());
        }
        if result.contains(SCRIPT_TMP_DIR) {
            let dir = self.script_dir()?;
            result = result.replace(SCRIPT_TMP_DIR, &dir.to_string_lossy());
        }
        Ok(result)
    }

    fn script_dir(&mut self) -> Result<PathBuf, SessionError> {
        if let Some(dir) = &self.script_dir {
            return Ok(dir.clone());
        }
        let root = self.root()?;
        let dir = tempfile::Builder::new()
            .prefix(&format!("{}-", self.script_name))
            .tempdir_in(&root)
            .map_err(|source| SessionError::DirCreation { path: root, source })?
            .keep();
        self.script_dir = Some(dir.clone());
        Ok(dir)
    }

    fn root(&mut self) -> Result<PathBuf, SessionError> {
        if let Some(root) = &self.root {
            return Ok(root.path().to_path_buf());
        }
        let root = tempfile::Builder::new()
            .prefix("qtiva-")
            .disable_cleanup(self.keep)
            .tempdir()
            .map_err(|source| SessionError::DirCreation {
                path: std::env::temp_dir(),
                source,
            })?;
        let path = root.path().to_path_buf();
        self.root = Some(root);
        Ok(path)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::BTreeMap;

    /// Paths of the run and the script directory, as an app gets them.
    fn launch(dirs: &mut TmpDirs) -> (PathBuf, PathBuf) {
        let mut profile = DesktopProfile {
            path: "/bin/app".into(),
            working_dir: Some(SCRIPT_TMP_DIR.into()),
            args: vec!["--data".into(), format!("{RUN_TMP_DIR}/app")],
            env: BTreeMap::from([("DATA".into(), SCRIPT_TMP_DIR.into())]),
            qt_libs: None,
        };
        dirs.substitute(&mut profile).unwrap();

        assert_eq!(profile.args[0], "--data");
        let script_dir = profile.working_dir.unwrap();
        assert_eq!(Path::new(&profile.env["DATA"]), script_dir);
        let run_dir = Path::new(&profile.args[1]).parent().unwrap().to_path_buf();
        assert!(run_dir.is_dir() && script_dir.is_dir());
        (run_dir, script_dir)
    }

    #[test]
    fn script_dir_changes_with_the_script() {
        let mut dirs = TmpDirs::new(false);
        dirs.start_script(Path::new("/scripts/first.js"));
        let first = launch(&mut dirs);
        // The same script starts an app again
        assert_eq!(launch(&mut dirs), first);

        dirs.start_script(Path::new("/scripts/second.js"));
        let second = launch(&mut dirs);
        assert_eq!(second.0, first.0);
        assert_ne!(second.1, first.1);
        let name = second.1.file_name().unwrap().to_string_lossy();
        assert!(name.starts_with("second-"), "{name}");

        assert_eq!(dirs.kept(), None);
        let root = first.0.parent().unwrap().to_path_buf();
        drop(dirs);
        assert!(!root.exists());
    }

    #[test]
    fn kept_dirs_stay_after_the_session() {
        let mut dirs = TmpDirs::new(true);
        dirs.start_script(Path::new("login.js"));
        let (run_dir, script_dir) = launch(&mut dirs);
        let root = dirs.kept().unwrap().to_path_buf();
        assert_eq!(run_dir.parent(), Some(root.as_path()));
        assert_eq!(script_dir.parent(), Some(root.as_path()));

        drop(dirs);
        assert!(run_dir.is_dir() && script_dir.is_dir());
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn nothing_is_created_without_markers() {
        let mut dirs = TmpDirs::new(true);
        let mut profile = DesktopProfile {
            path: "/bin/app".into(),
            working_dir: None,
            args: vec!["--verbose".into()],
            env: BTreeMap::new(),
            qt_libs: None,
        };
        dirs.substitute(&mut profile).unwrap();
        assert_eq!(profile.args, ["--verbose"]);
        assert_eq!(dirs.kept(), None);
    }
}
