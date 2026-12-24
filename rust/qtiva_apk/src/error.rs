use std::path::PathBuf;
use thiserror::Error;

#[derive(Debug, Error)]
pub enum ApkError {
    // === Analysis ===
    #[error("APK path is empty")]
    EmptyPath,

    #[error("APK not found: {0}")]
    ApkNotFound(PathBuf),

    #[error("Failed to read APK '{path}': {source}")]
    Io {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Failed to open APK as ZIP '{path}': {source}")]
    ZipError {
        path: PathBuf,
        source: zip::result::ZipError,
    },

    #[error("No native libraries found in APK (missing lib/ directory): {0}")]
    NoNativeLibs(PathBuf),

    #[error("Failed to parse ELF from APK entry '{entry}': {reason}")]
    ElfParseFailed { entry: String, reason: String },

    #[error("No Qt dependency found in APK: {0}")]
    NoQtDependency(PathBuf),

    #[error("Failed to determine Qt minor version from APK: {0}")]
    QtMinorNotDetected(PathBuf),

    #[error("No main application .so found in APK lib/{abi}/")]
    NoAppLib { abi: String },

    #[error(
        "Multiple ABI directories found in APK: {abis:?}. Specify 'architecture' in the config."
    )]
    MultipleAbis { abis: Vec<String> },

    #[error("APK has no libraries for '{abi}' ('architecture' in the config), only for: {abis:?}")]
    AbiNotFound { abi: String, abis: Vec<String> },

    // === Repack ===
    #[error("Required tools not found: {details}")]
    MissingTools { details: String },

    #[error("Android SDK not found (set ANDROID_HOME, ANDROID_SDK, or ANDROID_SDK_ROOT)")]
    AndroidSdkNotFound,

    #[error("No build-tools found in Android SDK: {sdk_path}")]
    NoBuildTools { sdk_path: PathBuf },

    #[error("Debug keystore not found at {0}")]
    DebugKeystoreNotFound(PathBuf),

    #[error("External command failed: {command} (exit code: {code})\n{stderr}")]
    CommandFailed {
        command: String,
        code: i32,
        stderr: String,
    },

    #[error("Failed to create temporary directory: {0}")]
    TempDirFailed(std::io::Error),

    #[error("No matching pack found for android-{abi}-qt{qt_major}{qt_minor}")]
    NoMatchingPack {
        abi: String,
        qt_major: u32,
        qt_minor: u32,
    },

    #[error(
        "Missing Qt libraries required by the agent: {libs:?}. Provide them via \
        'qt_libs' in the Android profile or enable 'unsafe_pack_libs_fallback'."
    )]
    MissingAgentDeps { libs: Vec<String> },

    // === ADB ===
    #[error("No Android devices connected")]
    NoDevices,

    #[error("Multiple devices connected, specify 'device' in config: {devices:?}")]
    MultipleDevices { devices: Vec<String> },

    #[error(
        "'{package}' is already running on '{device}': close it before launching it again, \
        Android keeps one copy of an app"
    )]
    AlreadyRunning { package: String, device: String },

    #[error("ADB command failed: {command}\n{stderr}")]
    AdbFailed { command: String, stderr: String },

    #[error("Failed to parse package/activity from APK: {reason}")]
    BadgingParseFailed { reason: String },

    #[error("ADB port range exhausted (all ports busy or u16 overflow)")]
    AdbPortExhausted,
}
