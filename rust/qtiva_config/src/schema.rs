/// JSON Schema of the config for editors, with English descriptions.
pub const SCHEMA_EN: &str = include_str!("schema/qtiva.en.json");
/// The same schema with Russian descriptions.
pub const SCHEMA_RU: &str = include_str!("schema/qtiva.ru.json");

#[cfg(test)]
mod tests {
    use super::*;
    use crate::raw::*;
    use qtiva_common::Platform;
    use serde::de::DeserializeOwned;
    use serde_yaml::Value;
    use std::{collections::BTreeSet, fmt::Debug};
    use strum::IntoEnumIterator;

    fn without_descriptions(value: Value) -> Value {
        match value {
            Value::Mapping(map) => map
                .into_iter()
                .filter(|(key, value)| key.as_str() != Some("description") || !value.is_string())
                .map(|(key, value)| (key, without_descriptions(value)))
                .collect::<serde_yaml::Mapping>()
                .into(),
            Value::Sequence(items) => items
                .into_iter()
                .map(without_descriptions)
                .collect::<Vec<_>>()
                .into(),
            value => value,
        }
    }

    /// Fields of a struct with `deny_unknown_fields`: serde lists them in the error.
    fn parsed_fields<T: DeserializeOwned + Debug>() -> BTreeSet<String> {
        let error = serde_yaml::from_str::<T>("no_such_field: 1").unwrap_err();
        let error = error.to_string();
        error
            .split('`')
            .skip(3)
            .step_by(2)
            .map(Into::into)
            .collect()
    }

    fn described_fields(object: &Value) -> BTreeSet<String> {
        let properties = object["properties"].as_mapping().unwrap();
        properties
            .keys()
            .map(|key| key.as_str().unwrap().to_string())
            .collect()
    }

    fn enum_values(definition: &Value) -> BTreeSet<&str> {
        let values = definition["enum"].as_sequence().unwrap();
        values.iter().map(|value| value.as_str().unwrap()).collect()
    }

    #[test]
    fn languages_differ_in_descriptions_only() {
        let en: Value = serde_yaml::from_str(SCHEMA_EN).unwrap();
        let ru: Value = serde_yaml::from_str(SCHEMA_RU).unwrap();
        assert_eq!(without_descriptions(en), without_descriptions(ru));
    }

    #[test]
    fn schema_has_the_fields_of_the_config() {
        let schema: Value = serde_yaml::from_str(SCHEMA_EN).unwrap();
        let definitions = &schema["definitions"];

        assert_eq!(described_fields(&schema), parsed_fields::<RawConfig>());
        assert_eq!(
            described_fields(&definitions["app"]),
            parsed_fields::<RawApp>()
        );
        let mut profile = described_fields(&definitions["desktop_profile"]);
        profile.extend(described_fields(&definitions["android_profile"]));
        assert_eq!(profile, parsed_fields::<RawProfile>());
        assert_eq!(
            described_fields(&definitions["record"]),
            parsed_fields::<RawRecordSection>()
        );
        assert_eq!(
            described_fields(&definitions["record_profile"]),
            parsed_fields::<RawRecordProfile>()
        );
        assert_eq!(
            described_fields(&definitions["playback"]),
            parsed_fields::<RawPlaybackSection>()
        );
        assert_eq!(
            described_fields(&definitions["playback_profile"]),
            parsed_fields::<RawPlaybackProfile>()
        );
    }

    #[test]
    fn schema_has_the_values_of_the_config() {
        let schema: Value = serde_yaml::from_str(SCHEMA_EN).unwrap();
        let definitions = &schema["definitions"];

        let platforms = enum_values(&definitions["target_platform"]);
        assert_eq!(platforms.len(), Platform::iter().count());
        for platform in Platform::iter() {
            assert!(platforms.contains(platform.as_ref()));
        }
        for value in enum_values(&definitions["text_index_behavior"]) {
            let yaml = format!("text_index_behavior: {value}");
            serde_yaml::from_str::<RawRecordProfile>(&yaml).unwrap();
        }
    }

    /// The schema lets them go without quotes, the app gets them as they are written.
    #[test]
    fn numbers_and_booleans_are_texts() {
        let profile: RawProfile = serde_yaml::from_str(
            r#"
args: [8080, 1.50, true]
env: { PORT: 0x10 }
device: 007
"#,
        )
        .unwrap();
        assert_eq!(profile.args, ["8080", "1.50", "true"]);
        assert_eq!(profile.env["PORT"], "0x10");
        assert_eq!(profile.device.as_deref(), Some("007"));
    }
}
