mod error;
mod generator;
mod records;

pub use error::RecordError;
pub use generator::{generate_and_write_script, GenerateJsOptions, GeneratedRecording};
pub use records::{EventType, RecordData};
