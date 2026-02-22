use thiserror::Error;

#[derive(Debug, Error)]
pub enum ConfigError {
    #[error("Config path is empty")]
    EmptyPath,
}
