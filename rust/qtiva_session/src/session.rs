use log::debug;
use std::{collections::BTreeMap, fs, path::Path};

use crate::{args::ParsedArgs, error::SessionError};
use qtiva_common::{LaunchMode, Platform};
use qtiva_config::{
    ProfileKind, ValidatedApp, ValidatedConfig, ValidatedPlaybackProfile, ValidatedProfile,
    ValidatedRecordProfile,
};
use qtiva_mapping::{MappingEntry, MappingError};
use qtiva_pack::PackInfo;
use qtiva_platform::{BinaryInfo, LaunchCommand, LaunchParams};

/// The selected mode profile.
enum SessionProfile {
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
    packs: Vec<PackInfo>,
}

/// Everything C++ needs to start the AUT.
#[derive(Debug)]
pub struct LaunchInfo {
    pub command: LaunchCommand,
    pub mapping: Vec<MappingEntry>,
    pub ro_address: String,
    pub app_id: String,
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
            let mapping_path = app.mapping();
            let mapping_path = if mapping_path.is_relative() {
                &config_dir.join(mapping_path)
            } else {
                mapping_path
            };
            let entries = if mapping_path.is_file() {
                qtiva_mapping::parse_and_validate_mapping(mapping_path)?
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

        let packs = PackInfo::find_all_packs()?;

        Ok(Self {
            project_name: config.project_name,
            mode,
            profile,
            apps: config.apps,
            mappings,
            packs,
        })
    }

    /// Prepare a launch command for the given application.
    ///
    /// `app_id` - key from `apps` in the YAML config.
    /// `hint`   - optional profile hint:
    ///   - Full profile key: `"linux-debug"`, `"android-arm64"` (starts with platform name).
    ///   - Suffix only: `"debug"` -> prepended with the priority platform.
    ///   - `None` -> bare platform name (e.g. `"linux"`).
    pub fn launch(&mut self, app_id: &str, hint: Option<&str>) -> Result<LaunchInfo, SessionError> {
        let run_index = {
            // TODO: избавиться от дублирования поиска
            let app = self
                .apps
                .get_mut(app_id)
                .ok_or_else(|| SessionError::AppNotFound(app_id.into()))?;
            let index = app.run_count();
            app.register_app_run()
                .map_err(|_| SessionError::AppRunCountOverflow(app_id.into()))?;
            index
        };

        let app = self
            .apps
            .get(app_id)
            .ok_or_else(|| SessionError::AppNotFound(app_id.into()))?;

        let (profile_key, profile) = self.resolve_profile(app_id, app, hint)?;
        debug!("Resolved profile '{}' for app '{}'", profile_key, app_id);

        match &profile.kind {
            ProfileKind::Desktop(desktop) => {
                let info = BinaryInfo::analyze(&desktop.path)?;
                let qt = info.qt_version().ok_or_else(|| {
                    qtiva_platform::PlatformError::NoQtDependency(desktop.path.clone().into())
                })?;

                let pack = PackInfo::select_pack(&self.packs, info.platform(), info.arch(), qt)
                    .ok_or_else(|| qtiva_platform::PlatformError::NoMatchingPack {
                        platform: info.platform().as_ref().into(),
                        arch: info.arch().as_ref().into(),
                        qt_major: qt.major(),
                        qt_minor: qt.minor(),
                        searched_dir: "(loaded packs)".into(),
                    })?;

                let ro_address = format!("local:qtiva_app_{app_id}_{run_index}");

                let params = LaunchParams {
                    app: &desktop.path,
                    args: &desktop.args,
                    env: &desktop.env,
                    working_dir: desktop.working_dir.as_deref(),
                    pack,
                    ro_address: &ro_address,
                    launch_mode: &self.mode,
                    app_id,
                };

                let command = LaunchCommand::build(&params)?;

                let mapping = self.mappings.get(app_id).cloned().unwrap_or_default();

                Ok(LaunchInfo {
                    command,
                    mapping,
                    ro_address,
                    app_id: app_id.into(),
                })
            }
            ProfileKind::Android(_) => Err(SessionError::Platform(
                qtiva_platform::PlatformError::LaunchNotSupported("android".into()),
            )),
        }
    }

    /// Determine the priority platform for profile resolution.
    fn priority_platform(&self) -> Platform {
        if let SessionProfile::Playback(ref pb) = self.profile {
            if let Some(tp) = pb.target_platform {
                return tp;
            }
        }
        Platform::host()
    }

    /// Resolve a profile for the given app based on hint and priority platform.
    fn resolve_profile<'a>(
        &self,
        app_id: &str,
        app: &'a ValidatedApp,
        hint: Option<&str>,
    ) -> Result<(String, &'a ValidatedProfile), SessionError> {
        let profile_key = match hint {
            // We only check is_some() here, since it indicates that the Platform was found;
            // the actual value doesn’t matter, as invalid profile names are already filtered
            // out during initial config validation.
            Some(h) if Platform::from_profile(h).is_some() => {
                // Full profile key provided (e.g. "linux-debug", "android")
                h.to_string()
            }
            Some(suffix) => {
                // Suffix only (e.g. "debug") -> "{priority_platform}-{suffix}"
                let platform = self.priority_platform();
                format!("{}-{}", platform.as_ref(), suffix)
            }
            None => {
                // No hint -> bare platform name
                self.priority_platform().as_ref().to_string()
            }
        };

        let profile =
            app.profiles()
                .get(&profile_key)
                .ok_or_else(|| SessionError::ProfileResolveError {
                    app_id: app_id.into(),
                    platform: profile_key.clone(),
                    hint: hint.map(String::from),
                })?;

        Ok((profile_key, profile))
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
    } else if !path.is_dir() {
        return Err(SessionError::IsNotDir(path.into()));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use qtiva_config::{DesktopProfile, ValidatedPlaybackProfile};
    use std::path::PathBuf;
    use std::time::Duration;

    /// Build a minimal Session for resolve_profile tests.
    fn make_session(profile: SessionProfile) -> Session {
        Session {
            project_name: "test".into(),
            mode: LaunchMode::Playback("playback".into()),
            profile,
            apps: BTreeMap::new(),
            mappings: BTreeMap::new(),
            packs: Vec::new(),
        }
    }

    fn make_playback_profile(target_platform: Option<Platform>) -> SessionProfile {
        SessionProfile::Playback(ValidatedPlaybackProfile {
            timeout: Duration::from_secs(5),
            show_elapsed: false,
            show_app_log: false,
            target_platform,
            screenshot_dir: None,
            scripts: Vec::new(),
        })
    }

    fn make_validated_profile(platform: Platform) -> ValidatedProfile {
        ValidatedProfile {
            platform,
            kind: ProfileKind::Desktop(DesktopProfile {
                path: PathBuf::from("/usr/bin/test_app"),
                working_dir: None,
                args: Vec::new(),
                env: BTreeMap::new(),
            }),
        }
    }

    fn make_app(profile_keys: &[&str]) -> ValidatedApp {
        let mut profiles = BTreeMap::new();
        for key in profile_keys {
            let platform = if key.starts_with("android") {
                Platform::Android
            } else if key.starts_with("macos") {
                Platform::MacOS
            } else if key.starts_with("windows") {
                Platform::Windows
            } else {
                Platform::Linux
            };
            profiles.insert(key.to_string(), make_validated_profile(platform));
        }
        ValidatedApp::new(PathBuf::from("mapping.yaml"), profiles)
    }

    #[test]
    fn resolve_no_hint_uses_host_platform() {
        let session = make_session(make_playback_profile(None));
        let app = make_app(&["linux", "macos", "android"]);

        let (key, _) = session.resolve_profile("my_app", &app, None).unwrap();
        // On this test host (Linux CI), should resolve to "linux"
        assert_eq!(key, Platform::host().as_ref());
    }

    #[test]
    fn resolve_no_hint_with_target_platform() {
        let session = make_session(make_playback_profile(Some(Platform::Android)));
        let app = make_app(&["linux", "android"]);

        let (key, profile) = session.resolve_profile("my_app", &app, None).unwrap();
        assert_eq!(key, "android");
        assert_eq!(profile.platform, Platform::Android);
    }

    #[test]
    fn resolve_full_hint_overrides_target_platform() {
        let session = make_session(make_playback_profile(Some(Platform::Android)));
        let app = make_app(&["linux", "linux-debug", "android"]);

        let (key, profile) = session
            .resolve_profile("my_app", &app, Some("linux-debug"))
            .unwrap();
        assert_eq!(key, "linux-debug");
        assert_eq!(profile.platform, Platform::Linux);
    }

    #[test]
    fn resolve_suffix_hint_uses_priority_platform() {
        let session = make_session(make_playback_profile(Some(Platform::Linux)));
        let app = make_app(&["linux", "linux-debug"]);

        let (key, _) = session
            .resolve_profile("my_app", &app, Some("debug"))
            .unwrap();
        assert_eq!(key, "linux-debug");
    }

    #[test]
    fn resolve_suffix_hint_with_android_target() {
        let session = make_session(make_playback_profile(Some(Platform::Android)));
        let app = make_app(&["android", "android-arm64"]);

        let (key, _) = session
            .resolve_profile("my_app", &app, Some("arm64"))
            .unwrap();
        assert_eq!(key, "android-arm64");
    }

    #[test]
    fn resolve_bare_platform_hint() {
        let session = make_session(make_playback_profile(Some(Platform::Android)));
        let app = make_app(&["linux", "android"]);

        // Hint "linux" is a full platform name -> used as-is, overriding target_platform
        let (key, profile) = session
            .resolve_profile("my_app", &app, Some("linux"))
            .unwrap();
        assert_eq!(key, "linux");
        assert_eq!(profile.platform, Platform::Linux);
    }

    #[test]
    fn resolve_unknown_profile_returns_error() {
        let session = make_session(make_playback_profile(None));
        let app = make_app(&["linux"]);

        let err = session
            .resolve_profile("my_app", &app, Some("nonexistent"))
            .unwrap_err();
        assert!(matches!(err, SessionError::ProfileResolveError { .. }));
    }

    #[test]
    fn resolve_app_not_found() {
        let mut session = make_session(make_playback_profile(None));
        let err = session.launch("nonexistent_app", None).unwrap_err();
        assert!(matches!(err, SessionError::AppNotFound(_)));
    }
}
