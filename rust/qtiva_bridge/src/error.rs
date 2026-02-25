#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CoreErrorType {
    Unknown,
    PathNotFound,
    MappingInvalidPath,
}

#[derive(Debug, Clone)]
pub struct CoreError {
    err_type: CoreErrorType,
    src_descr: Box<str>,
    src_abbr: &'static str,
}

impl Default for CoreError {
    fn default() -> Self {
        Self {
            err_type: CoreErrorType::Unknown,
            src_descr: "Unknown error".into(),
            src_abbr: "UNKNOWN",
        }
    }
}

impl CoreError {
    #[inline]
    pub fn new(err_type: CoreErrorType, description: String, abbr: &'static str) -> Self {
        Self {
            err_type,
            src_descr: description.into_boxed_str(),
            src_abbr: abbr,
        }
    }
    #[inline]
    pub fn err_type(&self) -> CoreErrorType {
        self.err_type
    }
    #[inline]
    pub fn err_description(&self) -> &str {
        &self.src_descr
    }
    #[inline]
    pub fn err_abbr(&self) -> &str {
        self.src_abbr
    }
    #[inline]
    pub fn to_string(&self) -> String {
        format!("[{}] {}", self.src_abbr, self.src_descr)
    }
}

// impl From<qtiva_config::ConfigError> for CoreError {
//     fn from(e: qtiva_config::ConfigError) -> Self {
//         use qtiva_config::ConfigError;
//         // let (err_type, abbr) = match &e {
//         //     ConfigError::EmptyPath => (CoreErrorType::PathNotFound, "CFG_EMPTY"),
//         // };
//         // CoreError::new(err_type, e.to_string(), abbr)
//     }
// }

impl From<qtiva_mapping::MappingError> for CoreError {
    fn from(e: qtiva_mapping::MappingError) -> Self {
        use qtiva_mapping::MappingError;
        let (err_type, abbr) = match &e {
            MappingError::EmptyPath => (CoreErrorType::PathNotFound, "MAP_EMPTY"),
        };
        CoreError::new(err_type, e.to_string(), abbr)
    }
}
