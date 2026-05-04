use log::{debug, warn};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use crate::error::PlatformError;
use qtiva_common::{LaunchMode, Platform};
use qtiva_pack::PackInfo;

const UNIX_ENV_PATH_SEPARATOR: &str = ":";
const WINDOWS_ENV_PATH_SEPARATOR: &str = ";";

/// A fully resolved command for launching the AUT with agent injection.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LaunchCommand {
    executable: PathBuf,
    args: Vec<String>,
    env: BTreeMap<String, String>,
    working_dir: Option<PathBuf>,
    ipc_server_name: String,
    /// Path to the agent shared library, populated only on platforms where
    /// the daemon must hand the path to a separate injector (Windows uses
    /// `WriteProcessMemory` + `LoadLibraryW`). On Linux / macOS the agent
    /// is injected via loader env vars in `env`, so this stays `None`.
    agent_lib_path: Option<PathBuf>,
}

/// Parameters needed to build a launch command.
pub struct LaunchParams<'a> {
    pub app: &'a Path,
    pub args: &'a [String],
    pub env: &'a BTreeMap<String, String>,
    pub working_dir: Option<&'a Path>,
    pub pack: &'a PackInfo,
    pub qt_lib_dir: Option<&'a Path>,
    pub unsafe_pack_libs_fallback: bool,
    pub ipc_server_name: &'a str,
    pub launch_mode: &'a LaunchMode,
    pub app_id: &'a str,
}

impl LaunchCommand {
    /// Build a launch command for the given platform and parameters.
    pub fn build(params: &LaunchParams) -> Result<Self, PlatformError> {
        match params.pack.manifest.pack.platform {
            Platform::Linux => build_linux_launch(params),
            Platform::MacOS => build_macos_launch(params),
            Platform::Windows => build_windows_launch(params),
            Platform::Android => Err(PlatformError::LaunchNotSupported("android".into())),
        }
    }

    #[inline]
    pub fn executable(&self) -> &Path {
        &self.executable
    }
    #[inline]
    pub fn args(&self) -> &[String] {
        &self.args
    }
    #[inline]
    pub fn env(&self) -> &BTreeMap<String, String> {
        &self.env
    }
    #[inline]
    pub fn working_dir(&self) -> Option<&Path> {
        self.working_dir.as_deref()
    }
    #[inline]
    pub fn ipc_server_name(&self) -> &str {
        &self.ipc_server_name
    }
    #[inline]
    pub fn agent_lib_path(&self) -> Option<&Path> {
        self.agent_lib_path.as_deref()
    }
}

// ==========================================================================
// Linux
// ==========================================================================

const LINUX_LOADER_VARS: &[(&str, &str)] = &[
    ("LD_PRELOAD", "QTIVA_ORIG_LD_PRELOAD"),
    ("LD_LIBRARY_PATH", "QTIVA_ORIG_LD_LIBRARY_PATH"),
];

fn build_linux_launch(params: &LaunchParams) -> Result<LaunchCommand, PlatformError> {
    let agent_lib = params.pack.agent_lib_path();
    if !agent_lib.exists() {
        return Err(PlatformError::AgentNotFound(agent_lib));
    }

    // Base env: system + config (config overrides)
    let mut env = assemble_base_env(params.env);
    snapshot_loader_originals(env.clone(), LINUX_LOADER_VARS, &mut env);

    // LD_PRELOAD: inject the agent
    let agent_str = agent_lib.display().to_string();
    build_unix_preload_env(&mut env, "LD_PRELOAD", &agent_str);

    // LD_LIBRARY_PATH: AUT's Qt libs first, then user's, then pack fallback:
    // LD_LIBRARY_PATH={qt_lib_dir}:{user's LD_LIBRARY_PATH}:{pack/lib if unsafe}
    if let Some(qt_dir) = params.qt_lib_dir {
        prepend_unix_env_path(&mut env, "LD_LIBRARY_PATH", &qt_dir.display().to_string());
    }
    if params.unsafe_pack_libs_fallback {
        let qt_deps_dir = params.pack.qt_deps_dir();
        if qt_deps_dir.is_dir() {
            append_unix_env_path(
                &mut env,
                "LD_LIBRARY_PATH",
                &qt_deps_dir.display().to_string(),
            );
        }
    }

    // qtiva-specific env vars for the agent
    set_agent_env(&mut env, params);

    // Validate that all Qt dependencies required by the agent are resolvable
    validate_agent_deps(params)?;

    debug!(
        "Linux launch: LD_PRELOAD={}, LD_LIBRARY_PATH={}",
        env.get("LD_PRELOAD").unwrap_or(&String::new()),
        env.get("LD_LIBRARY_PATH").unwrap_or(&String::new()),
    );

    Ok(LaunchCommand {
        executable: params.app.to_path_buf(),
        args: params.args.to_vec(),
        env,
        working_dir: params.working_dir.map(Path::to_path_buf),
        ipc_server_name: params.ipc_server_name.to_string(),
        agent_lib_path: None,
    })
}

// ==========================================================================
// macOS
// ==========================================================================

const MACOS_LOADER_VARS: &[(&str, &str)] = &[
    ("DYLD_INSERT_LIBRARIES", "QTIVA_ORIG_DYLD_INSERT_LIBRARIES"),
    ("DYLD_LIBRARY_PATH", "QTIVA_ORIG_DYLD_LIBRARY_PATH"),
    ("DYLD_FRAMEWORK_PATH", "QTIVA_ORIG_DYLD_FRAMEWORK_PATH"),
];

fn build_macos_launch(params: &LaunchParams) -> Result<LaunchCommand, PlatformError> {
    let agent_lib = params.pack.agent_lib_path();
    if !agent_lib.exists() {
        return Err(PlatformError::AgentNotFound(agent_lib));
    }

    // Base env: system + config (config overrides)
    let mut env = assemble_base_env(params.env);
    snapshot_loader_originals(env.clone(), MACOS_LOADER_VARS, &mut env);

    // DYLD_INSERT_LIBRARIES: inject the agent
    let agent_str = agent_lib.display().to_string();
    build_unix_preload_env(&mut env, "DYLD_INSERT_LIBRARIES", &agent_str);

    // DYLD_LIBRARY_PATH + DYLD_FRAMEWORK_PATH: AUT's Qt libs first, then
    // user's, then pack fallback
    if let Some(qt_dir) = params.qt_lib_dir {
        let qt_dir_str = qt_dir.display().to_string();
        prepend_unix_env_path(&mut env, "DYLD_LIBRARY_PATH", &qt_dir_str);
        prepend_unix_env_path(&mut env, "DYLD_FRAMEWORK_PATH", &qt_dir_str);
    }
    if params.unsafe_pack_libs_fallback {
        let qt_deps_dir = params.pack.qt_deps_dir();
        if qt_deps_dir.is_dir() {
            let qt_deps_str = qt_deps_dir.display().to_string();
            append_unix_env_path(&mut env, "DYLD_LIBRARY_PATH", &qt_deps_str);
            append_unix_env_path(&mut env, "DYLD_FRAMEWORK_PATH", &qt_deps_str);
        }
    }

    // qtiva-specific env vars for the agent
    set_agent_env(&mut env, params);

    // Validate that all Qt dependencies required by the agent are resolvable
    validate_agent_deps(params)?;

    debug!(
        "macOS launch: DYLD_INSERT_LIBRARIES={}, DYLD_LIBRARY_PATH={}",
        env.get("DYLD_INSERT_LIBRARIES").unwrap_or(&String::new()),
        env.get("DYLD_LIBRARY_PATH").unwrap_or(&String::new()),
    );

    Ok(LaunchCommand {
        executable: params.app.to_path_buf(),
        args: params.args.to_vec(),
        env,
        working_dir: params.working_dir.map(Path::to_path_buf),
        ipc_server_name: params.ipc_server_name.to_string(),
        agent_lib_path: None,
    })
}

// ==========================================================================
// Windows
// ==========================================================================

fn build_windows_launch(params: &LaunchParams) -> Result<LaunchCommand, PlatformError> {
    let agent_lib = params.pack.agent_lib_path();
    if !agent_lib.exists() {
        return Err(PlatformError::AgentNotFound(agent_lib));
    }

    // Base env: system + config (config overrides)
    let mut env = assemble_base_env(params.env);

    // PATH: AUT's Qt libs first, then user's, then pack fallback.
    if let Some(qt_dir) = params.qt_lib_dir {
        prepend_windows_env_path(&mut env, "PATH", &qt_dir.display().to_string());
    }
    if params.unsafe_pack_libs_fallback {
        let qt_deps_dir = params.pack.qt_deps_dir();
        if qt_deps_dir.is_dir() {
            append_windows_env_path(&mut env, "PATH", &qt_deps_dir.display().to_string());
        }
    }

    // qtiva-specific env vars for the agent
    set_agent_env(&mut env, params);

    // Force qDebug/qWarning/qInfo/qCritical to stderr instead of
    // OutputDebugString. When the AUT's stderr is a pipe (which it is
    // for us), Qt's default logger silently switches to the Win32
    // debugger API, and our pipe never sees those lines. This env var
    // (Qt 5.13+) overrides that decision. Skip if the user set it
    // explicitly via config so they can still opt out.
    env.entry("QT_FORCE_STDERR_LOGGING".into())
        .or_insert_with(|| "1".into());

    // Validate that all Qt dependencies required by the agent are resolvable
    validate_agent_deps(params)?;

    debug!(
        "Windows launch: agent_lib={}, PATH={}",
        agent_lib.display(),
        env.get("PATH").unwrap_or(&String::new()),
    );

    Ok(LaunchCommand {
        executable: params.app.to_path_buf(),
        args: params.args.to_vec(),
        env,
        working_dir: params.working_dir.map(Path::to_path_buf),
        ipc_server_name: params.ipc_server_name.to_string(),
        agent_lib_path: Some(agent_lib),
    })
}

// ==========================================================================
// Helpers
// ==========================================================================

// System env + config env
fn assemble_base_env(config_env: &BTreeMap<String, String>) -> BTreeMap<String, String> {
    let mut env = BTreeMap::new();
    for (k, v) in std::env::vars_os() {
        match (k.into_string(), v.into_string()) {
            (Ok(ks), Ok(vs)) => {
                insert_env(&mut env, ks, vs);
            }
            // TODO: non-utf values must be tested
            (Ok(ks), Err(_)) => {
                warn!("dropping non-UTF8 value for env var {ks}");
            }
            (Err(_), _) => {
                warn!("dropping non-UTF8 env key");
            }
        }
    }
    for (k, v) in config_env {
        insert_env(&mut env, k.clone(), v.clone());
    }
    env
}

#[cfg(windows)]
fn canonical_env_key(key: &str) -> String {
    if key.eq_ignore_ascii_case("PATH") {
        "PATH".into()
    } else {
        key.into()
    }
}

#[cfg(not(windows))]
fn canonical_env_key(key: &str) -> String {
    key.into()
}

fn insert_env(env: &mut BTreeMap<String, String>, key: String, value: String) {
    let key = canonical_env_key(&key);

    #[cfg(windows)]
    if let Some(existing_key) = env.keys().find(|k| k.eq_ignore_ascii_case(&key)).cloned() {
        env.remove(&existing_key);
    }

    env.insert(key, value);
}

// Save original non-qtiva vars for backuping them by agent after injection
fn snapshot_loader_originals(
    source: BTreeMap<String, String>,
    vars: &[(&str, &str)],
    dest: &mut BTreeMap<String, String>,
) {
    for (name, orig_key) in vars {
        if let Some(value) = source.get(*name) {
            if !value.is_empty() {
                dest.insert((*orig_key).into(), value.clone());
            }
        }
    }
}

/// Prepend a value to a PATH-like environment variable using the given separator.
fn prepend_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str, separator: &str) {
    match env.get(key) {
        Some(existing) if !existing.is_empty() => {
            env.insert(key.into(), format!("{value}{separator}{existing}"));
        }
        _ => {
            env.insert(key.into(), value.into());
        }
    }
}

/// Append a value to a PATH-like environment variable using the given separator.
fn append_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str, separator: &str) {
    match env.get(key) {
        Some(existing) if !existing.is_empty() => {
            env.insert(key.into(), format!("{existing}{separator}{value}"));
        }
        _ => {
            env.insert(key.into(), value.into());
        }
    }
}

fn prepend_unix_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str) {
    prepend_env_path(env, key, value, UNIX_ENV_PATH_SEPARATOR);
}

fn append_unix_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str) {
    append_env_path(env, key, value, UNIX_ENV_PATH_SEPARATOR);
}

fn prepend_windows_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str) {
    prepend_env_path(env, key, value, WINDOWS_ENV_PATH_SEPARATOR);
}

fn append_windows_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str) {
    append_env_path(env, key, value, WINDOWS_ENV_PATH_SEPARATOR);
}

/// Check if a library path looks like an ASan runtime library.
fn is_asan_lib(path: &str) -> bool {
    let filename = path.rsplit('/').next().unwrap_or(path);
    filename.starts_with("libasan") || filename.starts_with("libclang_rt.asan")
}

/// Build a preload-like environment variable using the given separator.
fn build_preload_env(env: &mut BTreeMap<String, String>, key: &str, agent: &str, separator: &str) {
    let existing = env.get(key).cloned().unwrap_or_default();

    if existing.is_empty() {
        env.insert(key.into(), agent.into());
        return;
    }

    let parts: Vec<&str> = existing.split(separator).collect();

    if !parts.is_empty() && is_asan_lib(parts[0]) {
        // ASan first, then agent, then the rest of the user's entries
        let mut result = String::from(parts[0]);
        result.push_str(separator);
        result.push_str(agent);
        for part in &parts[1..] {
            if !part.is_empty() {
                result.push_str(separator);
                result.push_str(part);
            }
        }
        env.insert(key.into(), result);
    } else {
        // Agent first, then the user's original value
        env.insert(key.into(), format!("{agent}{separator}{existing}"));
    }
}

fn build_unix_preload_env(env: &mut BTreeMap<String, String>, key: &str, agent: &str) {
    build_preload_env(env, key, agent, UNIX_ENV_PATH_SEPARATOR);
}

#[allow(dead_code)]
fn build_windows_preload_env(env: &mut BTreeMap<String, String>, key: &str, agent: &str) {
    build_preload_env(env, key, agent, WINDOWS_ENV_PATH_SEPARATOR);
}

/// Validate that all Qt dependencies required by the agent are available
/// in at least one of the configured library search directories.
fn validate_agent_deps(params: &LaunchParams) -> Result<(), PlatformError> {
    let agent_qt_deps = &params.pack.manifest.pack.qt_deps;
    if agent_qt_deps.is_empty() {
        return Ok(());
    }

    let pack_qt_deps_dir = params.pack.qt_deps_dir();
    let has_pack_fallback = params.unsafe_pack_libs_fallback && pack_qt_deps_dir.is_dir();

    let mut missing = Vec::new();
    for dep in agent_qt_deps {
        let found_in_qt_lib_dir = params
            .qt_lib_dir
            .map_or(false, |dir| dir.join(dep).exists());
        let found_in_pack = has_pack_fallback && pack_qt_deps_dir.join(dep).exists();

        if !found_in_qt_lib_dir && !found_in_pack {
            missing.push(dep.clone());
        }
    }

    if !missing.is_empty() {
        return Err(PlatformError::MissingAgentDeps { libs: missing });
    }

    Ok(())
}

/// Set qtiva-specific environment variables for the agent.
fn set_agent_env(env: &mut BTreeMap<String, String>, params: &LaunchParams) {
    env.insert(
        "QTIVA_IPC_SERVER_NAME".into(),
        params.ipc_server_name.into(),
    );
    env.insert(
        "QTIVA_LAUNCH_MODE".into(),
        params.launch_mode.as_ref().into(),
    );
    // TODO: remove, if we will not use it in agent
    env.insert("QTIVA_APP_ID".into(), params.app_id.into());
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn prepend_unix_to_empty() {
        let mut env = BTreeMap::new();
        prepend_unix_env_path(&mut env, "LD_PRELOAD", "/path/to/agent.so");
        assert_eq!(env["LD_PRELOAD"], "/path/to/agent.so");
    }

    #[test]
    fn prepend_unix_to_existing() {
        let mut env = BTreeMap::new();
        env.insert("LD_LIBRARY_PATH".into(), "/usr/lib".into());
        prepend_unix_env_path(&mut env, "LD_LIBRARY_PATH", "/opt/qt/lib");
        assert_eq!(env["LD_LIBRARY_PATH"], "/opt/qt/lib:/usr/lib");
    }

    #[test]
    fn append_unix_to_empty() {
        let mut env = BTreeMap::new();
        append_unix_env_path(&mut env, "LD_LIBRARY_PATH", "/fallback/lib");
        assert_eq!(env["LD_LIBRARY_PATH"], "/fallback/lib");
    }

    #[test]
    fn append_unix_to_existing() {
        let mut env = BTreeMap::new();
        env.insert("LD_LIBRARY_PATH".into(), "/usr/lib".into());
        append_unix_env_path(&mut env, "LD_LIBRARY_PATH", "/fallback/lib");
        assert_eq!(env["LD_LIBRARY_PATH"], "/usr/lib:/fallback/lib");
    }

    #[test]
    fn prepend_windows_to_empty() {
        let mut env = BTreeMap::new();
        prepend_windows_env_path(&mut env, "PATH", r"D:\qtiva\bin");
        assert_eq!(env["PATH"], r"D:\qtiva\bin");
    }

    #[test]
    fn prepend_windows_to_existing() {
        let mut env = BTreeMap::new();
        env.insert("PATH".into(), r"C:\Windows\System32".into());
        prepend_windows_env_path(&mut env, "PATH", r"D:\qtiva\bin");
        assert_eq!(env["PATH"], r"D:\qtiva\bin;C:\Windows\System32");
    }

    #[test]
    fn append_windows_to_empty() {
        let mut env = BTreeMap::new();
        append_windows_env_path(&mut env, "PATH", r"D:\fallback\bin");
        assert_eq!(env["PATH"], r"D:\fallback\bin");
    }

    #[test]
    fn append_windows_to_existing() {
        let mut env = BTreeMap::new();
        env.insert("PATH".into(), r"C:\Windows\System32".into());
        append_windows_env_path(&mut env, "PATH", r"D:\fallback\bin");
        assert_eq!(env["PATH"], r"C:\Windows\System32;D:\fallback\bin");
    }

    // === ASan detection ===

    #[test]
    fn asan_lib_gcc() {
        assert!(is_asan_lib("/usr/lib/libasan.so.8"));
        assert!(is_asan_lib("libasan.so.6"));
    }

    #[test]
    fn asan_lib_clang() {
        assert!(is_asan_lib(
            "/usr/lib/clang/17/lib/linux/libclang_rt.asan-x86_64.so"
        ));
        assert!(is_asan_lib("libclang_rt.asan-x86_64.so"));
    }

    #[test]
    fn asan_lib_not_asan() {
        assert!(!is_asan_lib("/usr/lib/libfoo.so"));
        assert!(!is_asan_lib("/path/to/agent.so"));
    }

    // === build_preload_env ===

    #[test]
    fn preload_unix_empty() {
        let mut env = BTreeMap::new();
        build_unix_preload_env(&mut env, "LD_PRELOAD", "/agent.so");
        assert_eq!(env["LD_PRELOAD"], "/agent.so");
    }

    #[test]
    fn preload_unix_no_asan() {
        let mut env = BTreeMap::new();
        env.insert("LD_PRELOAD".into(), "/user/lib.so".into());
        build_unix_preload_env(&mut env, "LD_PRELOAD", "/agent.so");
        assert_eq!(env["LD_PRELOAD"], "/agent.so:/user/lib.so");
    }

    #[test]
    fn preload_unix_with_asan_first() {
        let mut env = BTreeMap::new();
        env.insert(
            "LD_PRELOAD".into(),
            "/usr/lib/libasan.so.8:/user/lib.so".into(),
        );
        build_unix_preload_env(&mut env, "LD_PRELOAD", "/agent.so");
        assert_eq!(
            env["LD_PRELOAD"],
            "/usr/lib/libasan.so.8:/agent.so:/user/lib.so"
        );
    }

    #[test]
    fn preload_unix_with_asan_only() {
        let mut env = BTreeMap::new();
        env.insert("LD_PRELOAD".into(), "/usr/lib/libasan.so.8".into());
        build_unix_preload_env(&mut env, "LD_PRELOAD", "/agent.so");
        assert_eq!(env["LD_PRELOAD"], "/usr/lib/libasan.so.8:/agent.so");
    }

    #[test]
    fn preload_unix_with_clang_asan_first() {
        let mut env = BTreeMap::new();
        env.insert(
            "LD_PRELOAD".into(),
            "/usr/lib/clang/17/lib/linux/libclang_rt.asan-x86_64.so".into(),
        );
        build_unix_preload_env(&mut env, "LD_PRELOAD", "/agent.so");
        assert_eq!(
            env["LD_PRELOAD"],
            "/usr/lib/clang/17/lib/linux/libclang_rt.asan-x86_64.so:/agent.so"
        );
    }

    #[test]
    fn preload_unix_asan_not_first() {
        // ASan is present but NOT the first entry - agent goes first
        let mut env = BTreeMap::new();
        env.insert(
            "LD_PRELOAD".into(),
            "/user/lib.so:/usr/lib/libasan.so.8".into(),
        );
        build_unix_preload_env(&mut env, "LD_PRELOAD", "/agent.so");
        assert_eq!(
            env["LD_PRELOAD"],
            "/agent.so:/user/lib.so:/usr/lib/libasan.so.8"
        );
    }

    #[test]
    fn preload_windows_empty() {
        let mut env = BTreeMap::new();
        build_windows_preload_env(&mut env, "QTIVA_PRELOAD", r"D:\agent.dll");
        assert_eq!(env["QTIVA_PRELOAD"], r"D:\agent.dll");
    }

    #[test]
    fn preload_windows_no_asan() {
        let mut env = BTreeMap::new();
        env.insert("QTIVA_PRELOAD".into(), r"C:\user\lib.dll".into());
        build_windows_preload_env(&mut env, "QTIVA_PRELOAD", r"D:\agent.dll");
        assert_eq!(env["QTIVA_PRELOAD"], r"D:\agent.dll;C:\user\lib.dll");
    }

    #[test]
    fn preload_windows_with_asan_first() {
        let mut env = BTreeMap::new();
        env.insert(
            "QTIVA_PRELOAD".into(),
            r"/usr/lib/libasan.so.8;C:\user\lib.dll".into(),
        );
        build_windows_preload_env(&mut env, "QTIVA_PRELOAD", r"D:\agent.dll");
        assert_eq!(
            env["QTIVA_PRELOAD"],
            r"/usr/lib/libasan.so.8;D:\agent.dll;C:\user\lib.dll"
        );
    }

    #[test]
    fn base_env_merges_system_and_config() {
        let base = assemble_base_env(&BTreeMap::new());
        if let Some(system_path) = std::env::var_os("PATH").and_then(|v| v.into_string().ok()) {
            assert_eq!(base.get("PATH"), Some(&system_path));
        }

        let mut config = BTreeMap::new();
        config.insert("PATH".into(), "/override".into());
        let base = assemble_base_env(&config);
        assert_eq!(base["PATH"], "/override");
    }

    #[test]
    fn base_env_config_wins_on_conflict() {
        // Pick an env key that definitely exists in system env, override it
        let mut config = BTreeMap::new();
        config.insert("HOME".into(), "/custom/home".into());
        let base = assemble_base_env(&config);
        assert_eq!(base["HOME"], "/custom/home");
    }

    #[cfg(windows)]
    #[test]
    fn insert_env_canonicalizes_windows_path_key() {
        let mut env = BTreeMap::new();
        insert_env(&mut env, "Path".into(), r"C:\Windows\System32".into());
        insert_env(&mut env, "PATH".into(), r"D:\qtiva\bin".into());

        assert_eq!(env.len(), 1);
        assert_eq!(env["PATH"], r"D:\qtiva\bin");
        assert!(!env.contains_key("Path"));
    }

    #[test]
    fn snapshot_saves_nonempty() {
        let mut env = BTreeMap::new();
        env.insert("LD_PRELOAD".into(), "/existing.so".into());
        snapshot_loader_originals(env.clone(), LINUX_LOADER_VARS, &mut env);
        assert_eq!(env["QTIVA_ORIG_LD_PRELOAD"], "/existing.so");
        // LD_LIBRARY_PATH was absent - no QTIVA_ORIG key for it
        assert!(!env.contains_key("QTIVA_ORIG_LD_LIBRARY_PATH"));
    }

    #[test]
    fn snapshot_skips_empty() {
        let mut env = BTreeMap::new();
        env.insert("LD_PRELOAD".into(), "".into());
        snapshot_loader_originals(env.clone(), LINUX_LOADER_VARS, &mut env);
        assert!(!env.contains_key("QTIVA_ORIG_LD_PRELOAD"));
    }

    #[test]
    fn snapshot_skips_missing() {
        let mut env = BTreeMap::new();
        snapshot_loader_originals(env.clone(), LINUX_LOADER_VARS, &mut env);
        assert!(!env.contains_key("QTIVA_ORIG_LD_PRELOAD"));
        assert!(!env.contains_key("QTIVA_ORIG_LD_LIBRARY_PATH"));
    }

    #[test]
    fn snapshot_macos_vars() {
        let mut env = BTreeMap::new();
        env.insert("DYLD_INSERT_LIBRARIES".into(), "/existing.dylib".into());
        env.insert("DYLD_FRAMEWORK_PATH".into(), "/Frameworks".into());
        snapshot_loader_originals(env.clone(), MACOS_LOADER_VARS, &mut env);
        assert_eq!(env["QTIVA_ORIG_DYLD_INSERT_LIBRARIES"], "/existing.dylib");
        assert_eq!(env["QTIVA_ORIG_DYLD_FRAMEWORK_PATH"], "/Frameworks");
        assert!(!env.contains_key("QTIVA_ORIG_DYLD_LIBRARY_PATH"));
    }

    #[test]
    fn agent_env_vars_set() {
        let manifest = qtiva_pack::PackManifest {
            pack: qtiva_pack::PackSection {
                id: "linux-x86_64-qt68".into(),
                platform: Platform::Linux,
                arch: "x86_64".into(),
                qt_version: "6.8.3".into(),
                qt_major: 6,
                qt_minor: 8,
                qt_deps: vec![],
                pack_version: "0.0.0".into(),
                core_version: "0.0.0".into(),
            },
        };
        let pack = PackInfo {
            path: PathBuf::from("/packs/qtiva-pack-linux-x86_64-qt68"),
            manifest,
        };
        let app_env = BTreeMap::new();
        let mode = LaunchMode::Playback("playback".into());
        let params = LaunchParams {
            app: Path::new("/usr/bin/myapp"),
            args: &[],
            env: &app_env,
            working_dir: None,
            pack: &pack,
            qt_lib_dir: None,
            unsafe_pack_libs_fallback: false,
            ipc_server_name: "qtiva_app_main_0",
            launch_mode: &mode,
            app_id: "main_app",
        };

        let mut env = BTreeMap::new();
        set_agent_env(&mut env, &params);
        assert_eq!(env["QTIVA_IPC_SERVER_NAME"], "qtiva_app_main_0");
        assert_eq!(env["QTIVA_LAUNCH_MODE"], "playback");
        assert_eq!(env["QTIVA_APP_ID"], "main_app");
    }
}
