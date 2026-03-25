use log::debug;
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use crate::error::PlatformError;
use qtiva_common::{LaunchMode, Platform};
use qtiva_pack::PackInfo;

/// A fully resolved command for launching the AUT with agent injection.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LaunchCommand {
    pub executable: PathBuf,
    pub args: Vec<String>,
    pub env: BTreeMap<String, String>,
    pub working_dir: Option<PathBuf>,
    pub ipc_server_name: String,
}

/// Parameters needed to build a launch command.
pub struct LaunchParams<'a> {
    pub app: &'a Path,
    pub args: &'a [String],
    pub env: &'a BTreeMap<String, String>,
    pub working_dir: Option<&'a Path>,
    pub pack: &'a PackInfo,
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
}

// ==========================================================================
// Linux
// ==========================================================================

fn build_linux_launch(params: &LaunchParams) -> Result<LaunchCommand, PlatformError> {
    let agent_lib = params.pack.agent_lib_path();
    if !agent_lib.exists() {
        return Err(PlatformError::AgentNotFound(agent_lib));
    }

    let qt_deps_dir = params.pack.qt_deps_dir();
    if !qt_deps_dir.is_dir() {
        return Err(PlatformError::QtDepsNotFound(qt_deps_dir));
    }

    let mut env = params.env.clone();

    // LD_PRELOAD: inject the agent
    let agent_str = agent_lib.display().to_string();
    prepend_env_path(&mut env, "LD_PRELOAD", &agent_str);

    // LD_LIBRARY_PATH: ensure Qt deps from the pack are found
    let qt_deps_str = qt_deps_dir.display().to_string();
    prepend_env_path(&mut env, "LD_LIBRARY_PATH", &qt_deps_str);

    // qtiva-specific env vars for the agent
    set_agent_env(&mut env, params);

    debug!(
        "Linux launch: LD_PRELOAD={}, LD_LIBRARY_PATH={}",
        agent_str, qt_deps_str
    );

    Ok(LaunchCommand {
        executable: params.app.to_path_buf(),
        args: params.args.to_vec(),
        env,
        working_dir: params.working_dir.map(Path::to_path_buf),
        ipc_server_name: params.ipc_server_name.to_string(),
    })
}

// ==========================================================================
// macOS
// ==========================================================================

fn build_macos_launch(params: &LaunchParams) -> Result<LaunchCommand, PlatformError> {
    let agent_lib = params.pack.agent_lib_path();
    if !agent_lib.exists() {
        return Err(PlatformError::AgentNotFound(agent_lib));
    }

    let qt_deps_dir = params.pack.qt_deps_dir();
    if !qt_deps_dir.is_dir() {
        return Err(PlatformError::QtDepsNotFound(qt_deps_dir));
    }

    let mut env = params.env.clone();

    // DYLD_INSERT_LIBRARIES: inject the agent
    let agent_str = agent_lib.display().to_string();
    prepend_env_path(&mut env, "DYLD_INSERT_LIBRARIES", &agent_str);

    // DYLD_LIBRARY_PATH + DYLD_FRAMEWORK_PATH: ensure Qt deps from the pack are found
    let qt_deps_str = qt_deps_dir.display().to_string();
    prepend_env_path(&mut env, "DYLD_LIBRARY_PATH", &qt_deps_str);
    prepend_env_path(&mut env, "DYLD_FRAMEWORK_PATH", &qt_deps_str);

    // qtiva-specific env vars for the agent
    set_agent_env(&mut env, params);

    debug!(
        "macOS launch: DYLD_INSERT_LIBRARIES={}, DYLD_LIBRARY_PATH={}",
        agent_str, qt_deps_str
    );

    Ok(LaunchCommand {
        executable: params.app.to_path_buf(),
        args: params.args.to_vec(),
        env,
        working_dir: params.working_dir.map(Path::to_path_buf),
        ipc_server_name: params.ipc_server_name.to_string(),
    })
}

// ==========================================================================
// Windows - stub
// ==========================================================================

fn build_windows_launch(_params: &LaunchParams) -> Result<LaunchCommand, PlatformError> {
    // TODO: return executable path + DLL path as arguments for the C++ injector.
    //
    // Windows injection uses CreateProcess(SUSPENDED) + CreateRemoteThread(LoadLibraryW),
    // which is implemented in C++ (5-windows-injector.cpp).
    // The Rust side needs to provide:
    //   - Path to the target executable
    //   - Path to the agent DLL
    //   - Extra arguments
    // The C++ injector handles the rest.
    Err(PlatformError::LaunchNotSupported("windows".into()))
}

// ==========================================================================
// Helpers
// ==========================================================================

/// Prepend a value to a PATH-like environment variable (colon-separated on Unix).
fn prepend_env_path(env: &mut BTreeMap<String, String>, key: &str, value: &str) {
    let separator = if cfg!(windows) { ";" } else { ":" };
    match env.get(key) {
        Some(existing) if !existing.is_empty() => {
            env.insert(key.into(), format!("{value}{separator}{existing}"));
        }
        _ => {
            env.insert(key.into(), value.into());
        }
    }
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
    env.insert("QTIVA_APP_ID".into(), params.app_id.into());
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn prepend_to_empty() {
        let mut env = BTreeMap::new();
        prepend_env_path(&mut env, "LD_PRELOAD", "/path/to/agent.so");
        assert_eq!(env["LD_PRELOAD"], "/path/to/agent.so");
    }

    #[test]
    fn prepend_to_existing() {
        let mut env = BTreeMap::new();
        env.insert("LD_LIBRARY_PATH".into(), "/usr/lib".into());
        prepend_env_path(&mut env, "LD_LIBRARY_PATH", "/opt/qt/lib");
        assert_eq!(env["LD_LIBRARY_PATH"], "/opt/qt/lib:/usr/lib");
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
