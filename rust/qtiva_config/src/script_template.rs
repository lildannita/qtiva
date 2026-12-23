use serde::{de::Error as _, Deserialize, Deserializer};

use crate::ConfigError;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct IndexSpec {
    placeholder: String,
    width: usize,
}

impl IndexSpec {
    #[inline]
    pub fn placeholder(&self) -> &str {
        &self.placeholder
    }

    #[inline]
    pub fn width(&self) -> usize {
        self.width
    }
}

pub fn parse_index_spec(template: &str) -> Result<Option<IndexSpec>, ConfigError> {
    let mut found = None;
    let mut index = 0usize;
    let bytes = template.as_bytes();

    while index < bytes.len() {
        if bytes[index] != b'{' {
            index += 1;
            continue;
        }

        let end = template[index..]
            .find('}')
            .ok_or_else(|| ConfigError::InvalidFieldValue {
                field: "script_template".into(),
                value: template.into(),
                expected: "all placeholders must be closed".into(),
            })?;

        let token = &template[index + 1..index + end];

        if token.starts_with("index") {
            if found.is_some() {
                return Err(ConfigError::InvalidFieldValue {
                    field: "script_template".into(),
                    value: token.into(),
                    expected: "multiple {index} placeholders are not supported".into(),
                });
            }

            let width = if token == "index" {
                0
            } else if let Some(raw_width) = token.strip_prefix("index:") {
                raw_width
                    .parse::<usize>()
                    .map_err(|_| ConfigError::InvalidFieldValue {
                        field: "script_template".into(),
                        value: token.into(),
                        expected: "valid index format".into(),
                    })?
            } else {
                return Err(ConfigError::InvalidFieldValue {
                    field: "script_template".into(),
                    value: token.into(),
                    expected: "{index[:size]}, {timestamp}, {date}, {time}, {datetime}, {project}, {record_profile}, {platform}".into(),
                });
            };

            found = Some(IndexSpec {
                placeholder: format!("{{{token}}}"),
                width,
            });
        } else if !matches!(
            token,
            "timestamp" | "date" | "time" | "datetime" | "project" | "record_profile" | "platform"
        ) {
            return Err(ConfigError::InvalidFieldValue {
                field: "script_template".into(),
                value: token.into(),
                expected: "{index[:size]}, {timestamp}, {date}, {time}, {datetime}, {project}, {record_profile}, {platform}".into(),
            });
        }

        index += end + 1;
    }

    Ok(found)
}

pub fn validate_script_template(template: &str) -> Result<(), ConfigError> {
    if template.trim().is_empty() {
        return Err(ConfigError::InvalidFieldValue {
            field: "script_template".into(),
            value: template.into(),
            expected: "non-empty script template".into(),
        });
    }
    if template.contains(['/', '\\']) {
        return Err(ConfigError::InvalidFieldValue {
            field: "script_template".into(),
            value: template.into(),
            expected: "a file name, the folder is set in output_dir".into(),
        });
    }

    parse_index_spec(template).map(|_| ())
}

pub(crate) fn deserialize_script_template<'de, D>(de: D) -> Result<String, D::Error>
where
    D: Deserializer<'de>,
{
    let value = String::deserialize(de)?;
    validate_script_template(&value).map_err(D::Error::custom)?;
    Ok(value)
}

pub(crate) fn deserialize_script_template_opt<'de, D>(de: D) -> Result<Option<String>, D::Error>
where
    D: Deserializer<'de>,
{
    let value = Option::<String>::deserialize(de)?;
    if let Some(ref template) = value {
        validate_script_template(template).map_err(D::Error::custom)?;
    }
    Ok(value)
}
