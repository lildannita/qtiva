use thiserror::Error;

#[derive(Debug, Error)]
pub enum MappingError {
    #[error("Mapping path is empty")]
    EmptyPath,

    #[error("Failed to read mapping file '{path}': {source}")]
    Io {
        path: String,
        source: std::io::Error,
    },

    #[error("YAML syntax error in mapping file '{path}': {source}")]
    Yaml {
        path: String,
        source: serde_yaml::Error,
    },

    #[error("Mapping file '{path}': entry #{index}: missing required field '{field}'")]
    MissingField {
        path: String,
        index: usize,
        field: &'static str,
    },

    #[error(
        "Mapping file '{path}': entry #{index}: id '{id}' is invalid \
             - must match [a-zA-Z_][a-zA-Z0-9_]* and be at most 128 characters"
    )]
    InvalidId {
        path: String,
        index: usize,
        id: String,
    },

    #[error("Mapping file '{path}': entry #{index}: path is empty")]
    EmptyEntryPath { path: String, index: usize },

    #[error("Mapping file '{path}': entry #{index}: path '{entry_path}' contains empty segment")]
    EmptyPathSegment {
        path: String,
        index: usize,
        entry_path: String,
    },

    #[error(
        "Mapping file '{path}': duplicate id '{id}' \
             (first at entry #{first}, duplicate at entry #{duplicate})"
    )]
    DuplicateId {
        path: String,
        id: String,
        first: usize,
        duplicate: usize,
    },

    #[error(
        "Mapping file '{path}': expected a YAML sequence (list of entries), \
             got a different type"
    )]
    NotASequence { path: String },
}
