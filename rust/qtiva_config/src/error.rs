use thiserror::Error;

#[derive(Debug, Error)]
pub enum ConfigError {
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

    #[error("App '{app_id}', profile '{profile}': invalid fields for platform '{platform}': {fields}")]
    InvalidProfileFields {
        app_id: String,
        profile: String,
        platform: String,
        fields: String,
    },
}
