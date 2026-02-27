use serde::Deserialize;

/// Raw mapping entry as parsed from YAML.
/// Fields are `Option` so we can give precise error messages for missing fields.
#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct RawMappingEntry {
    pub id: Option<String>,
    pub path: Option<String>,
    pub description: Option<String>,
}
