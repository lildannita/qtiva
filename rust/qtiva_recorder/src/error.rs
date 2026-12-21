use std::path::PathBuf;
use thiserror::Error;

#[derive(Debug, Error)]
pub enum RecordError {
    #[error("Record data does not contain a live launch for instance '{instance_id}'")]
    MissingLiveInstance { instance_id: String },

    #[error("Launch event for instance '{instance_id}' is duplicated before close")]
    DuplicateLaunch { instance_id: String },

    #[error("JSON params for action '{action}' are invalid: {source}")]
    InvalidJsonParams {
        action: String,
        source: serde_json::Error,
    },

    #[error("Verification of property '{property}' has an invalid JSON value: {source}")]
    InvalidVerificationValue {
        property: String,
        source: serde_json::Error,
    },

    #[error("Action '{action}' requires JSON object params")]
    ParamsMustBeObject { action: String },

    #[error("Action '{action}' is not supported by script generation")]
    UnsupportedAction { action: String },

    #[error("Action '{action}' is missing required param '{param}'")]
    MissingParam { action: String, param: &'static str },

    #[error("Action '{action}' has invalid enum value '{value}' for '{param}'")]
    InvalidEnumValue {
        action: String,
        param: &'static str,
        value: String,
    },

    #[error("Action '{action}' has invalid value for param '{param}'")]
    InvalidParamType { action: String, param: &'static str },

    #[error("Generated filename for template '{template}' is empty")]
    EmptyGeneratedFilename { template: String },

    #[error("Failed to prepare output directory '{path}': {source}")]
    OutputDirIo {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Failed to scan output directory '{path}': {source}")]
    OutputDirScan {
        path: PathBuf,
        source: std::io::Error,
    },

    #[error("Failed to write generated script '{path}': {source}")]
    ScriptWrite {
        path: PathBuf,
        source: std::io::Error,
    },
}
