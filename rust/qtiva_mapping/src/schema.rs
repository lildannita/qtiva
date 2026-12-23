/// JSON Schema of a mapping file for editors, with English descriptions.
pub const SCHEMA_EN: &str = include_str!("schema/mapping.en.json");
/// The same schema with Russian descriptions.
pub const SCHEMA_RU: &str = include_str!("schema/mapping.ru.json");

#[cfg(test)]
mod tests {
    use super::*;
    use crate::raw::RawMappingEntry;
    use serde_yaml::Value;
    use std::collections::BTreeSet;

    #[test]
    fn schema_has_the_fields_of_an_entry() {
        // serde lists the known fields in the error
        let error = serde_yaml::from_str::<RawMappingEntry>("no_such_field: 1").unwrap_err();
        let error = error.to_string();
        let parsed: BTreeSet<_> = error.split('`').skip(3).step_by(2).collect();

        for text in [SCHEMA_EN, SCHEMA_RU] {
            let schema: Value = serde_yaml::from_str(text).unwrap();
            let properties = schema["items"]["properties"].as_mapping().unwrap();
            let described: BTreeSet<_> = properties.keys().filter_map(Value::as_str).collect();
            assert_eq!(described, parsed);
        }
    }
}
