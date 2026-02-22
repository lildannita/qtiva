use thiserror::Error;

#[derive(Debug, Error)]
pub enum MappingError {
    #[error("Mapping path is empty")]
    EmptyPath,
}
