use log::debug;
use std::{
    collections::BTreeMap,
    path::{Path, PathBuf},
};

use crate::{
    args::ParsedArgs, editor, error::SessionError, tmp_dirs::TmpDirs, utils::ensure_dir, AppCatalog,
};
use qtiva_apk::{AndroidLaunch, AndroidTools, ApkBadging, ApkError, ApkInfo, RepackedApk};
use qtiva_common::{Arch, LaunchMode, Platform};
use qtiva_config::{
    AndroidProfile, DesktopProfile, ProfileKind, ValidatedApp, ValidatedConfig,
    ValidatedPlaybackProfile, ValidatedProfile, ValidatedRecordProfile,
};
use qtiva_mapping::{MappingEntry, MappingError};
use qtiva_pack::PackInfo;
use qtiva_platform::{BinaryInfo, LaunchCommand, LaunchParams, PlatformError};
use qtiva_recorder::{GenerateJsOptions, RecordData};

/// Base port for ADB forwarding (in a rarely-used range, away from ADB 5037
/// and emulator ports 5554-5585).
const ADB_BASE_PORT: u16 = 38100;

/// The selected mode profile.
#[allow(dead_code)]
enum SessionProfile {
    Record(ValidatedRecordProfile),
    Playback(ValidatedPlaybackProfile),
}

/// Platform-specific launch data.
#[derive(Debug)]
pub enum LaunchKind {
    Desktop(LaunchCommand),
    Android(AndroidLaunch),
}

/// Everything C++ needs to start the AUT.
#[derive(Debug)]
pub struct LaunchInfo {
    kind: LaunchKind,
    mapping: Vec<MappingEntry>,
    app_id: String,
    profile_key: String,
}

impl LaunchInfo {
    #[inline]
    pub fn kind(&self) -> &LaunchKind {
        &self.kind
    }
    #[inline]
    pub fn mapping(&self) -> &[MappingEntry] {
        &self.mapping
    }
    #[inline]
    pub fn app_id(&self) -> &str {
        &self.app_id
    }
    #[inline]
    pub fn profile_key(&self) -> &str {
        &self.profile_key
    }
}

/// Fully resolved project context.
pub struct Session {
    project_name: String,
    config_path: PathBuf,
    mode: LaunchMode,
    profile: SessionProfile,
    unsafe_pack_libs_fallback: bool,
    apps: BTreeMap<String, ValidatedApp>,
    mappings: BTreeMap<String, Vec<MappingEntry>>,
    packs: Vec<PackInfo>,
    run_count: u16,
    next_android_port: u16,
    android_launches: Vec<AndroidLaunch>,
    android_tools: Option<AndroidTools>,
    tmp_dirs: TmpDirs,
}

impl Session {
    #[inline]
    pub fn project_name(&self) -> &str {
        &self.project_name
    }
    #[inline]
    pub fn mode(&self) -> &LaunchMode {
        &self.mode
    }
    pub fn app_logging_enabled(&self) -> bool {
        match &self.profile {
            SessionProfile::Record(_) => true,
            SessionProfile::Playback(profile) => profile.show_app_log,
        }
    }

    // Playback mode getters
    #[inline]
    pub fn default_timeout_ms(&self) -> u64 {
        match &self.profile {
            SessionProfile::Record(_) => unreachable!("playback info requested in record mode"),
            SessionProfile::Playback(profile) => profile.timeout.as_millis() as u64,
        }
    }
    #[inline]
    pub fn show_elapsed(&self) -> bool {
        match &self.profile {
            SessionProfile::Record(_) => unreachable!("playback info requested in record mode"),
            SessionProfile::Playback(profile) => profile.show_elapsed,
        }
    }
    #[inline]
    pub fn step_delay_ms(&self) -> u64 {
        match &self.profile {
            SessionProfile::Record(_) => unreachable!("playback info requested in record mode"),
            SessionProfile::Playback(profile) => profile.step_delay.as_millis() as u64,
        }
    }
    #[inline]
    pub fn scripts_len(&self) -> usize {
        match &self.profile {
            SessionProfile::Record(_) => unreachable!("playback info requested in record mode"),
            SessionProfile::Playback(profile) => profile.scripts.len(),
        }
    }
    #[inline]
    pub fn script_at(&self, index: usize) -> &Path {
        match &self.profile {
            SessionProfile::Record(_) => unreachable!("playback info requested in record mode"),
            SessionProfile::Playback(profile) => {
                profile.scripts.get(index).expect("index out of bounds")
            }
        }
    }
    /// Call before a single script runs: from here on it has its own temporary directory.
    pub fn start_script(&mut self, index: usize) {
        let script = self.script_at(index).to_path_buf();
        self.tmp_dirs.start_script(&script);
    }
    #[inline]
    pub fn kept_tmp_dir(&self) -> Option<&Path> {
        self.tmp_dirs.kept()
    }
    #[inline]
    pub fn mapping_len_for(&self, app_id: &str) -> usize {
        self.mappings
            .get(app_id)
            .expect(format!("no mapping for app_id {app_id}").as_str())
            .len()
    }
    pub fn mapping_data_at_for(&self, app_id: &str, index: usize) -> (&str, &str) {
        let mapping = self
            .mappings
            .get(app_id)
            .expect(format!("no mapping for app_id {app_id}").as_str());
        let data = mapping.get(index).expect("index out of bounds");
        (data.id(), data.path())
    }

    pub fn new(args: &[&str]) -> Result<Self, SessionError> {
        let parsed_args = ParsedArgs::parse(args)?;
        let mode = parsed_args.mode;
        let config_path = Path::new(&parsed_args.config_path);
        let config_dir = config_path
            .parent()
            .ok_or_else(|| SessionError::NoParentDir(config_path.display().to_string()))?;

        let config = qtiva_config::parse_and_validate_config(config_path)?;

        // Extract and deeply validate the selected profile
        let profile = extract_profile(&mode, &config, config_dir, &parsed_args.scripts)?;

        // Record: every app may get new entries, a missing mapping is an empty one.
        // Playback: a mapping is read at the first launch of its app (`launch`), so apps
        // the scripts never launch need no mapping.
        let mut mappings = BTreeMap::new();
        if matches!(mode, LaunchMode::Record(_)) {
            for (app_id, app) in &config.apps {
                let mapping_path = resolve_mapping_path(app, config_dir);
                let entries = if mapping_path.is_file() {
                    qtiva_mapping::parse_and_validate_mapping(&mapping_path)?
                } else {
                    Vec::new()
                };
                mappings.insert(app_id.clone(), entries);
            }
        }

        let packs = PackInfo::find_all_packs()?;

        Ok(Self {
            project_name: config.project_name,
            config_path: config_path.to_path_buf(),
            mode,
            profile,
            unsafe_pack_libs_fallback: config.unsafe_pack_libs_fallback,
            apps: config.apps,
            mappings,
            packs,
            run_count: 0,
            next_android_port: ADB_BASE_PORT,
            android_launches: Vec::new(),
            // Lazy initialization when first `launch_android` will be called
            android_tools: None,
            tmp_dirs: TmpDirs::new(parsed_args.keep_tmp),
        })
    }

    fn config_dir(&self) -> &Path {
        self.config_path.parent().expect("checked in Session::new")
    }

    /// Build flat catalog for all {app} + {profile} combinations.
    pub fn build_app_catalog(&self) -> AppCatalog {
        AppCatalog::build(&self.apps)
    }

    pub fn try_to_init_android_tools(&mut self) -> Result<(), ApkError> {
        if self.android_tools.is_none() {
            self.android_tools = Some(AndroidTools::discover()?);
        }
        Ok(())
    }

    /// Prepare and launch an application.
    ///
    /// `app_id` - key from `apps` in the YAML config.
    /// `hint`   - optional profile hint:
    ///   - Full profile key: `"linux-debug"`, `"android-arm64"` (starts with platform name).
    ///   - Suffix only: `"debug"` -> prepended with the priority platform.
    ///   - `None` -> bare platform name (e.g. `"linux"`).
    pub fn launch(&mut self, app_id: &str, hint: Option<&str>) -> Result<LaunchInfo, SessionError> {
        let run_index = self.allocate_run_index()?;
        let ipc_server_name = qtiva_common::ipc_server_name(app_id, run_index);

        let app = self
            .apps
            .get(app_id)
            .ok_or_else(|| SessionError::AppNotFound(app_id.into()))?;

        let (profile_key, profile) = self.resolve_profile(app_id, app, hint)?;
        debug!("Resolved profile '{}' for app '{}'", profile_key, app_id);

        if !self.mappings.contains_key(app_id) {
            let mapping_path = resolve_mapping_path(app, self.config_dir());
            if !mapping_path.is_file() {
                return Err(SessionError::Mapping(MappingError::Io {
                    path: mapping_path.display().to_string(),
                    source: std::io::Error::new(
                        std::io::ErrorKind::NotFound,
                        format!("mapping file not found: {}", mapping_path.display()),
                    ),
                }));
            }
            let entries = qtiva_mapping::parse_and_validate_mapping(&mapping_path)?;
            self.mappings.insert(app_id.into(), entries);
        }

        let mut kind = profile.kind.clone();
        // First the substitution: a path that starts with a temporary directory is absolute after it
        if let ProfileKind::Desktop(desktop) = &mut kind {
            self.tmp_dirs.substitute(desktop)?;
        }
        resolve_app_paths(&mut kind, self.config_dir());

        match &kind {
            ProfileKind::Desktop(desktop) => {
                self.launch_desktop(app_id, profile_key.as_str(), desktop, &ipc_server_name)
            }
            ProfileKind::Android(android) => {
                self.launch_android(app_id, profile_key.as_str(), android, &ipc_server_name)
            }
        }
    }

    /// Allocate a global run index. Incremented on every launch.
    fn allocate_run_index(&mut self) -> Result<u16, SessionError> {
        let index = self.run_count;
        self.run_count = self
            .run_count
            .checked_add(1)
            .ok_or(SessionError::RunCountOverflow)?;
        Ok(index)
    }

    /// Desktop launch: analyze binary, select pack, build launch command.
    fn launch_desktop(
        &self,
        app_id: &str,
        profile_key: &str,
        desktop: &DesktopProfile,
        ipc_server_name: &str,
    ) -> Result<LaunchInfo, SessionError> {
        let info = BinaryInfo::analyze(&desktop.path)?;
        let qt = info
            .qt_version()
            .ok_or_else(|| PlatformError::NoQtDependency(desktop.path.clone().into()))?;

        let pack = PackInfo::select_pack(&self.packs, info.platform(), info.arch(), qt)
            .ok_or_else(|| PlatformError::NoMatchingPack {
                platform: info.platform().as_ref().into(),
                arch: info.arch().as_ref().into(),
                qt_major: qt.major(),
                qt_minor: qt.minor(),
                searched_dir: "(loaded packs)".into(),
            })?;

        let qt_lib_dir = desktop.qt_libs.as_deref().or_else(|| info.qt_lib_dir());

        let params = LaunchParams {
            app: &desktop.path,
            args: &desktop.args,
            env: &desktop.env,
            working_dir: desktop.working_dir.as_deref(),
            pack,
            qt_lib_dir,
            unsafe_pack_libs_fallback: self.unsafe_pack_libs_fallback,
            ipc_server_name,
            launch_mode: &self.mode,
            app_id,
        };

        let command = LaunchCommand::build(&params)?;
        let mapping = self.mappings.get(app_id).cloned().unwrap_or_default();

        Ok(LaunchInfo {
            kind: LaunchKind::Desktop(command),
            mapping,
            app_id: app_id.into(),
            profile_key: profile_key.into(),
        })
    }

    /// Android launch: analyze APK, parse manifest, repack, execute full ADB pipeline.
    fn launch_android(
        &mut self,
        app_id: &str,
        profile_key: &str,
        android: &AndroidProfile,
        ipc_server_name: &str,
    ) -> Result<LaunchInfo, SessionError> {
        // Ensure tools are initialized
        let _ = self.try_to_init_android_tools()?;
        let android_tools = self.android_tools.as_ref().unwrap();

        // Step 1: Parse APK manifest
        let badging = ApkBadging::parse(&android_tools, &android.apk)?;

        // Step 2: Determine ABI hint from config
        let abi_hint = if android.architecture.is_empty() {
            None
        } else {
            Some(
                Arch::from_android_abi(&android.architecture).ok_or_else(|| {
                    qtiva_apk::ApkError::NoAppLib {
                        abi: android.architecture.clone(),
                    }
                })?,
            )
        };

        // Step 3: Analyze APK
        let apk_info = ApkInfo::analyze(&android.apk, abi_hint)?;
        let abi = apk_info.abi();

        // Step 4: Find matching pack
        let pack =
            PackInfo::select_pack(&self.packs, Platform::Android, abi, apk_info.qt_version())
                .ok_or_else(|| qtiva_apk::ApkError::NoMatchingPack {
                    abi: abi.as_ref().to_string(),
                    qt_major: apk_info.qt_version().major(),
                    qt_minor: apk_info.qt_version().minor(),
                })?;

        // Step 5: Repack APK
        let pack_fallback_dir = if self.unsafe_pack_libs_fallback {
            Some(pack.qt_deps_dir())
        } else {
            None
        };
        let repack = RepackedApk::repack(
            &android.apk,
            &apk_info,
            abi,
            pack,
            &android_tools,
            badging.lib_name(),
            &android.qt_libs,
            pack_fallback_dir.as_deref(),
        )?;

        // Step 6: Resolve device
        let device = qtiva_apk::resolve_device(&android_tools, &android.device)?;

        // Step 7: The install below would kill a running copy of the app
        self.android_launches.retain(AndroidLaunch::is_running);
        let is_already_running = self
            .android_launches
            .iter()
            .any(|launch| launch.device() == device && launch.package() == badging.package());
        if is_already_running {
            return Err(SessionError::Apk(ApkError::AlreadyRunning {
                package: badging.package().into(),
                device,
            }));
        }

        // Step 8: Execute full ADB pipeline (forward + install + start).
        let android_info = AndroidLaunch::launch(
            &android_tools,
            &device,
            repack.signed_apk(),
            abi,
            &badging,
            app_id,
            ipc_server_name,
            &mut self.next_android_port,
            self.mode.as_ref(),
            &android.intent_extras,
        )?;
        self.android_launches.push(android_info.clone());

        // RepackedApk is dropped here as APK already installed on device
        drop(repack);

        let mapping = self.mappings.get(app_id).cloned().unwrap_or_default();

        Ok(LaunchInfo {
            kind: LaunchKind::Android(android_info),
            mapping,
            app_id: app_id.into(),
            profile_key: profile_key.into(),
        })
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
    pub fn flush_recordered_data(&mut self, data: RecordData) -> Result<(), SessionError> {
        let (record_profile_name, record_profile) = match (&self.mode, &self.profile) {
            (LaunchMode::Record(name), SessionProfile::Record(profile)) => (name.as_str(), profile),
            _ => {
                unreachable!("in theory we can't call this function outside record mode");
            }
        };

        // Real paths: apps may write the path of one file in different ways
        let mapping_paths = self
            .apps
            .iter()
            .map(|(app_id, app)| {
                let path = resolve_mapping_path(app, self.config_dir());
                let path = std::path::absolute(&path).unwrap_or(path);
                // A new file does not exist yet, its folder may
                let real_path = path.canonicalize().or_else(|error| {
                    let (Some(dir), Some(name)) = (path.parent(), path.file_name()) else {
                        return Err(error);
                    };
                    dir.canonicalize().map(|dir| dir.join(name))
                });
                (app_id.clone(), real_path.unwrap_or(path))
            })
            .collect();

        let generated = qtiva_recorder::generate_and_write_script(
            &data,
            &GenerateJsOptions {
                project_name: &self.project_name,
                record_profile_name,
                host_platform: Platform::host(),
                record_profile,
                existing_mappings: &self.mappings,
                mapping_paths: &mapping_paths,
            },
        )?;

        for (mapping_path, entries) in generated.new_mapping_entries() {
            qtiva_mapping::append_mapping_entries(mapping_path, entries)?;
        }

        Ok(())
    }

    /// Call after `flush_recordered_data`: the recording is saved even if this fails.
    pub fn refresh_editor_ids(&self) -> Result<(), SessionError> {
        let mapping_paths: Vec<_> = self
            .apps
            .values()
            .map(|app| resolve_mapping_path(app, self.config_dir()))
            .collect();
        editor::refresh_ids(&self.config_path, &mapping_paths)
    }

    fn resolve_profile<'a>(
        &self,
        app_id: &str,
        app: &'a ValidatedApp,
        hint: Option<&str>,
    ) -> Result<(String, &'a ValidatedProfile), SessionError> {
        let profile_key = match hint {
            // We only check is_some() here, since it indicates that the Platform was found;
            // the actual value doesn't matter, as invalid profile names are already filtered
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

fn resolve_mapping_path(app: &ValidatedApp, config_dir: &Path) -> PathBuf {
    let mapping = app.mapping();
    if mapping.is_relative() {
        config_dir.join(mapping)
    } else {
        mapping.to_path_buf()
    }
}

/// Absolute paths: the app starts in `working_dir`, a relative one would be looked for there.
fn resolve_app_paths(kind: &mut ProfileKind, config_dir: &Path) {
    let paths: Vec<&mut PathBuf> = match kind {
        ProfileKind::Desktop(desktop) => std::iter::once(&mut desktop.path)
            .chain(&mut desktop.working_dir)
            .chain(&mut desktop.qt_libs)
            .collect(),
        ProfileKind::Android(android) => vec![&mut android.apk, &mut android.qt_libs],
    };
    for path in paths {
        resolve_path(path, config_dir);
        if let Ok(absolute) = std::path::absolute(&*path) {
            *path = absolute;
        }
    }
}

// Profile extraction and deep path validation.
fn extract_profile(
    mode: &LaunchMode,
    config: &ValidatedConfig,
    config_dir: &Path,
    cli_scripts: &[String],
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

            // `cli_scripts` (from `--script`) replace the scripts of a playback profile
            if cli_scripts.is_empty() {
                for script in &mut profile.scripts {
                    resolve_path(script, config_dir);
                }
            } else {
                // From the current directory
                profile.scripts = cli_scripts
                    .iter()
                    .map(|script| std::path::absolute(script).unwrap_or_else(|_| script.into()))
                    .collect();
            }
            for script in &profile.scripts {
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

#[cfg(test)]
mod tests {
    use super::*;
    use qtiva_config::{DesktopProfile, ValidatedPlaybackProfile};
    use std::path::PathBuf;
    use std::time::Duration;

    /// Build a minimal Session for unit tests.
    fn make_session(profile: SessionProfile) -> Session {
        Session {
            project_name: "test".into(),
            config_path: PathBuf::from("/tmp/qtiva_test_config/qtiva.yml"),
            mode: LaunchMode::Playback("playback".into()),
            profile,
            unsafe_pack_libs_fallback: false,
            apps: BTreeMap::new(),
            mappings: BTreeMap::new(),
            packs: Vec::new(),
            run_count: 0,
            next_android_port: ADB_BASE_PORT,
            android_launches: Vec::new(),
            android_tools: None,
            tmp_dirs: TmpDirs::new(false),
        }
    }

    fn make_record_session() -> Session {
        Session {
            project_name: "test".into(),
            config_path: PathBuf::from("/tmp/qtiva_test_config/qtiva.yml"),
            mode: LaunchMode::Record("record".into()),
            profile: SessionProfile::Record(ValidatedRecordProfile {
                output_dir: PathBuf::from("/tmp/qtiva_test_scripts"),
                script_template: "test_{date}_{index:03}.js".into(),
                indent_width: 4,
                text_index_behavior: qtiva_config::TextIndexBehavior::OnlyIndex,
                generate_cycles: false,
                cycle_min_count: 3,
                platform_in_launch: true,
            }),
            unsafe_pack_libs_fallback: false,
            apps: BTreeMap::new(),
            mappings: BTreeMap::new(),
            packs: Vec::new(),
            run_count: 0,
            next_android_port: ADB_BASE_PORT,
            android_launches: Vec::new(),
            android_tools: None,
            tmp_dirs: TmpDirs::new(false),
        }
    }

    fn make_playback_profile(target_platform: Option<Platform>) -> SessionProfile {
        SessionProfile::Playback(ValidatedPlaybackProfile {
            timeout: Duration::from_secs(5),
            show_elapsed: false,
            show_app_log: false,
            step_delay: Duration::ZERO,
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
                qt_libs: None,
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
    fn allocate_run_index_increments() {
        let mut session = make_session(make_playback_profile(None));
        assert_eq!(session.allocate_run_index().unwrap(), 0);
        assert_eq!(session.allocate_run_index().unwrap(), 1);
        assert_eq!(session.allocate_run_index().unwrap(), 2);
        assert_eq!(session.run_count, 3);
    }

    #[test]
    fn allocate_run_index_overflow() {
        let mut session = make_session(make_playback_profile(None));
        session.run_count = u16::MAX;
        let err = session.allocate_run_index().unwrap_err();
        assert!(matches!(err, SessionError::RunCountOverflow));
    }

    #[test]
    fn resolve_no_hint_uses_host_platform() {
        let session = make_session(make_playback_profile(None));
        let app = make_app(&["linux", "macos", "android", "windows"]);

        let (key, _) = session.resolve_profile("my_app", &app, None).unwrap();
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
    fn launch_app_not_found() {
        let mut session = make_session(make_playback_profile(None));
        let err = session.launch("nonexistent_app", None).unwrap_err();
        assert!(matches!(err, SessionError::AppNotFound(_)));
    }

    #[test]
    fn playback_launch_without_mapping_file_fails() {
        let mut session = make_session(make_playback_profile(None));
        session
            .apps
            .insert("app_a".into(), make_app(&[Platform::host().as_ref()]));
        let err = session.launch("app_a", None).unwrap_err();
        assert!(matches!(
            err,
            SessionError::Mapping(MappingError::Io { .. })
        ));
    }

    #[test]
    fn launch_increments_run_count() {
        let mut session = make_session(make_playback_profile(None));
        session.apps.insert("app_a".into(), make_app(&["linux"]));
        session.apps.insert("app_b".into(), make_app(&["linux"]));
        assert_eq!(session.run_count, 0);

        // launch will fail (no real binary), but run_count should still increment
        let _ = session.launch("app_a", None);
        assert_eq!(session.run_count, 1);

        let _ = session.launch("app_b", None);
        assert_eq!(session.run_count, 2);

        let _ = session.launch("app_a", None);
        assert_eq!(session.run_count, 3);
    }

    #[test]
    fn record_mode_launch_increments_run_count() {
        let mut session = make_record_session();
        session.apps.insert("app_a".into(), make_app(&["linux"]));
        assert_eq!(session.run_count, 0);

        let _ = session.launch("app_a", None);
        assert_eq!(session.run_count, 1);
    }

    #[test]
    fn record_mode_resolve_profile() {
        let session = make_record_session();
        let host = Platform::host();
        let app = make_app(&[host.as_ref(), "android"]);

        // Record mode without target_platform uses host platform
        let (key, _) = session.resolve_profile("my_app", &app, None).unwrap();
        assert_eq!(key, host.as_ref());
    }
    #[test]
    fn flush_recorded_data_writes_script_and_mapping() {
        let dir = tempfile::tempdir().unwrap();
        let scripts_dir = dir.path().join("scripts");
        let mappings_dir = dir.path().join("mappings");
        std::fs::create_dir_all(&scripts_dir).unwrap();
        std::fs::create_dir_all(&mappings_dir).unwrap();

        let mapping_rel = PathBuf::from("mappings/main_app.yaml");
        let mapping_abs = dir.path().join(&mapping_rel);
        std::fs::write(&mapping_abs, "- id: existing_btn\n  path: Main/Existing\n").unwrap();

        let mut profiles = BTreeMap::new();
        profiles.insert("linux".to_string(), make_validated_profile(Platform::Linux));
        let mut apps = BTreeMap::new();
        apps.insert(
            "main_app".to_string(),
            ValidatedApp::new(mapping_rel, profiles),
        );

        let mut mappings = BTreeMap::new();
        mappings.insert(
            "main_app".to_string(),
            vec![MappingEntry::new(
                "existing_btn".into(),
                "Main/Existing".into(),
                None,
            )],
        );

        let mut session = Session {
            project_name: "demo".into(),
            config_path: dir.path().join("qtiva.yml"),
            mode: LaunchMode::Record("default".into()),
            profile: SessionProfile::Record(ValidatedRecordProfile {
                output_dir: scripts_dir.clone(),
                script_template: "test_{index:03}.js".into(),
                indent_width: 4,
                text_index_behavior: qtiva_config::TextIndexBehavior::OnlyIndex,
                generate_cycles: false,
                cycle_min_count: 3,
                platform_in_launch: true,
            }),
            unsafe_pack_libs_fallback: false,
            apps,
            mappings,
            packs: Vec::new(),
            run_count: 0,
            next_android_port: ADB_BASE_PORT,
            android_launches: Vec::new(),
            android_tools: None,
            tmp_dirs: TmpDirs::new(false),
        };

        let mut data = RecordData::new();
        data.add_event(
            qtiva_recorder::EventType::Launch,
            "main",
            "main_app",
            "linux",
        );
        data.add_action(
            "main",
            "buttonClick",
            "Main/NewButton",
            r#"{"target_hint":"Login"}"#,
        );
        data.add_event(qtiva_recorder::EventType::Close, "main", "", "");

        session.flush_recordered_data(data).unwrap();

        let scripts = std::fs::read_dir(&scripts_dir).unwrap().count();
        assert_eq!(scripts, 1);
        let mapping_text = std::fs::read_to_string(mapping_abs).unwrap();
        assert!(mapping_text.contains("- id: existing_btn"));
        assert!(mapping_text.contains("- id: Login"));
    }

    #[test]
    fn apps_with_one_mapping_file_share_ids() {
        for copy_mapping in ["app.yml", "sub/../app.yml"] {
            let dir = tempfile::tempdir().unwrap();
            std::fs::create_dir(dir.path().join("sub")).unwrap();

            let mut session = make_record_session();
            session.config_path = dir.path().join("qtiva.yml");
            let SessionProfile::Record(profile) = &mut session.profile else {
                unreachable!();
            };
            profile.output_dir = dir.path().into();
            for (app_id, mapping) in [("app", "app.yml"), ("copy", copy_mapping)] {
                session.apps.insert(
                    app_id.into(),
                    ValidatedApp::new(mapping.into(), BTreeMap::new()),
                );
            }

            let mut data = RecordData::new();
            for (instance_id, app_id, ok_path) in
                [("first", "app", "Main/Ok1"), ("second", "copy", "Main/Ok2")]
            {
                data.add_event(
                    qtiva_recorder::EventType::Launch,
                    instance_id,
                    app_id,
                    "linux",
                );
                for (path, hint) in [
                    ("Main/Login", r#"{"target_hint":"Login"}"#),
                    (ok_path, r#"{"target_hint":"OK"}"#),
                ] {
                    data.add_action(instance_id, "buttonClick", path, hint);
                }
            }
            session.flush_recordered_data(data).unwrap();

            let entries =
                qtiva_mapping::parse_and_validate_mapping(&dir.path().join("app.yml")).unwrap();
            let entries: Vec<_> = entries.iter().map(|e| (e.id(), e.path())).collect();
            assert_eq!(
                entries,
                [
                    ("Login", "Main/Login"),
                    ("OK", "Main/Ok1"),
                    ("OK_2", "Main/Ok2")
                ],
                "mapping of the copy: {copy_mapping}"
            );
        }
    }

    #[test]
    fn app_paths_start_from_config_dir() {
        let current_dir = std::env::current_dir().unwrap();
        let absolute = current_dir.join("other/lib");

        // `qtiva qtiva.yml` gives an empty config dir
        for config_dir in ["", "converter"] {
            let base = current_dir.join(config_dir);

            let mut desktop = ProfileKind::Desktop(DesktopProfile {
                path: "./bin/converter".into(),
                working_dir: Some("data".into()),
                args: vec!["./file".into()],
                env: BTreeMap::new(),
                qt_libs: Some(absolute.clone()),
            });
            resolve_app_paths(&mut desktop, Path::new(config_dir));
            assert_eq!(
                desktop,
                ProfileKind::Desktop(DesktopProfile {
                    path: base.join("bin/converter"),
                    working_dir: Some(base.join("data")),
                    args: vec!["./file".into()],
                    env: BTreeMap::new(),
                    qt_libs: Some(absolute.clone()),
                })
            );

            let make_android = |apk: PathBuf, qt_libs: PathBuf| {
                ProfileKind::Android(AndroidProfile {
                    apk,
                    architecture: String::new(),
                    device: String::new(),
                    intent_extras: Vec::new(),
                    qt_libs,
                })
            };
            let mut android = make_android("converter.apk".into(), "qt/lib".into());
            resolve_app_paths(&mut android, Path::new(config_dir));
            assert_eq!(
                android,
                make_android(base.join("converter.apk"), base.join("qt/lib"))
            );
        }
    }

    #[test]
    fn cli_scripts_replace_profile_scripts() {
        let dir = tempfile::tempdir().unwrap();
        std::fs::write(dir.path().join("from_config.js"), "").unwrap();
        let cli_script = dir.path().join("from_cli.js");
        std::fs::write(&cli_script, "").unwrap();
        let config_path = dir.path().join("qtiva.yml");
        std::fs::write(
            &config_path,
            r#"
project: demo
apps:
  app:
    mapping: app.yml
    profiles:
      linux:
        path: /bin/app
playback:
  scripts: ["from_config.js"]
            "#,
        )
        .unwrap();
        let config = qtiva_config::parse_and_validate_config(&config_path).unwrap();
        let mode = LaunchMode::Playback("playback".into());
        let scripts = |cli: &[String]| match extract_profile(&mode, &config, dir.path(), cli) {
            Ok(SessionProfile::Playback(profile)) => profile.scripts,
            _ => panic!("not a playback profile"),
        };

        assert_eq!(scripts(&[]), vec![dir.path().join("from_config.js")]);
        assert_eq!(
            scripts(&[cli_script.display().to_string()]),
            vec![cli_script.clone()]
        );

        let missing = dir.path().join("missing.js").display().to_string();
        assert!(matches!(
            extract_profile(&mode, &config, dir.path(), &[missing]),
            Err(SessionError::ScriptNotFound(_))
        ));
    }
}
