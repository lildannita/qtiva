use thiserror::Error;

#[derive(Debug, Error)]
pub enum ConfigError {
    // === General ===
    #[error("Config path is empty")]
    EmptyPath,

    #[error("Config contains empty variable reference")]
    EmptyVar,

    #[error("Config contains unclosed variable reference")]
    UnclosedVar(String),

    #[error("Failed to determine parent directory for config path '{0}'")]
    NoParentDir(String),

    #[error("Failed to read/parse .env file: {0}")]
    Dotenv(#[from] dotenvy::Error),

    #[error("Failed to read config file: {0}")]
    Io(#[from] std::io::Error),

    #[error("YAML syntax error: {0}")]
    Yaml(#[from] serde_yaml::Error),

    #[error("Missing required field: {0}")]
    MissingField(String),

    #[error("Invalid value for field '{field}': '{value}' (expected: {expected})")]
    InvalidFieldValue {
        field: String,
        value: String,
        expected: String,
    },

    #[error("Invalid duration '{value}': {reason}")]
    InvalidDuration { value: String, reason: &'static str },

    // === Apps ===
    #[error("App '{app_id}': missing required field '{field}'")]
    MissingAppField { app_id: String, field: &'static str },

    #[error("App '{0}': no profiles defined")]
    NoProfiles(String),

    #[error("App '{app_id}', profile '{profile}': unknown platform")]
    UnknownProfilePlatform { app_id: String, profile: String },

    #[error("App '{app_id}', profile '{profile}': empty suffix")]
    EmptyProfileSuffix { app_id: String, profile: String },

    #[error("App '{app_id}', profile '{profile}': unresolved variable '{var_name}'")]
    UnresolvedVar {
        app_id: String,
        profile: String,
        var_name: String,
    },

    #[error("App '{app_id}', profile '{profile}': missing required field '{field}'")]
    MissingProfileField {
        app_id: String,
        profile: String,
        field: &'static str,
    },

    #[error("App '{app_id}': copy_of references non-existent app '{parent_id}'")]
    CopyOfNotFound { app_id: String, parent_id: String },

    #[error("App '{app_id}': circular copy_of chain: {chain}")]
    CopyOfCircularChain { app_id: String, chain: String },

    #[error(
        "App '{app_id}', profile '{profile}': invalid fields for platform '{platform}': {fields}"
    )]
    InvalidProfileFields {
        app_id: String,
        profile: String,
        platform: String,
        fields: String,
    },

    // === Record/Playback profiles ===
    #[error("{section} profile '{profile}': must start with '{prefix}'")]
    InvalidSectionProfileName {
        section: String,
        profile: String,
        prefix: String,
    },

    #[error("{section} profile '{profile}': empty suffix after '{prefix}'")]
    EmptySectionProfileSuffix {
        section: String,
        profile: String,
        prefix: String,
    },

    #[error("{section} profile '{profile}': missing required field '{field}'")]
    MissingSectionProfileRequiredField {
        section: String,
        profile: String,
        field: String,
    },

    #[error("{section} profile '{profile}': copy_of references non-existent profile '{parent}'")]
    SectionCopyOfNotFound {
        section: String,
        profile: String,
        parent: String,
    },

    #[error("{section} profile '{profile}': circular copy_of chain: {chain}")]
    SectionCopyOfCircularChain {
        section: String,
        profile: String,
        chain: String,
    },

    // === CLI arguments ===
    #[error("Usage: qtiva <config_path> --record[-<name>] | --playback[-<name>]")]
    Usage,

    #[error("Cannot specify both --record and --playback")]
    ConflictingModes,

    #[error("No config path provided")]
    NoConfigPath,

    #[error("No mode specified (--record or --playback)")]
    NoMode,

    #[error("Unknown argument: {0}")]
    UnknownArgument(String),

    // === Mapping ===
    #[error("Mapping error: {0}")]
    Mapping(#[from] qtiva_mapping::MappingError),
}
