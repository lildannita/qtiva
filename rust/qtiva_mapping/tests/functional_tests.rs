use std::path::Path;

use qtiva_mapping::{
    append_mapping_entries, parse_and_validate_mapping, parse_and_validate_mapping_str,
    MappingEntry, MappingError,
};

macro_rules! tests_data {
    ($rel:expr) => {{
        std::path::PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("tests")
            .join("data")
            .join($rel)
    }};
}

// ==========================================================================
// API basics
// ==========================================================================

#[test]
fn empty_path_returns_error() {
    let err = parse_and_validate_mapping(Path::new("")).unwrap_err();
    assert!(matches!(err, MappingError::EmptyPath));
}

#[test]
fn nonexistent_file_returns_io_error() {
    let err = parse_and_validate_mapping(Path::new("/nonexistent/mapping.yaml")).unwrap_err();
    assert!(matches!(err, MappingError::Io { .. }), "got: {err:?}");
}

#[test]
fn bad_yaml_returns_yaml_error() {
    let err = parse_and_validate_mapping(&tests_data!("bad_syntax.yaml")).unwrap_err();
    assert!(matches!(err, MappingError::Yaml { .. }), "got: {err:?}");
}

#[test]
fn not_a_sequence_returns_yaml_error() {
    let err = parse_and_validate_mapping(&tests_data!("not_a_sequence.yaml")).unwrap_err();
    // serde_yaml will fail to deserialize a mapping as Vec
    assert!(matches!(err, MappingError::Yaml { .. }), "got: {err:?}");
}

// ==========================================================================
// Valid mapping
// ==========================================================================

#[test]
fn valid_mapping_full_structure() {
    let entries = parse_and_validate_mapping(&tests_data!("valid_mapping.yaml")).unwrap();
    assert_eq!(entries.len(), 4);

    let e0 = MappingEntry::new(
        "login_button".into(),
        "MainWin/QQuickLoader/StartScreen/QQuickStackLayout/Page/QQuickColumnLayout/Button".into(),
        Some("Войти в профиль".into()),
    );
    assert_eq!(entries[0], e0);

    let e1 = MappingEntry::new(
        "skip_button".into(),
        "MainWin/QQuickLoader/StartScreen/QQuickStackLayout/Page/QQuickColumnLayout/QQuickRowLayout/Button".into(),
        Some("Пропустить".into()));
    assert_eq!(entries[1], e1);

    let e2 = MappingEntry::new(
        "search_field".into(),
        "MainWin/MainScreen/QQuickColumnLayout/SearchBar/QQuickTextInput".into(),
        Some("Поле поиска".into()),
    );
    assert_eq!(entries[2], e2);

    let e3 = MappingEntry::new(
        "_settings_btn".into(),
        "MainWin/MainScreen/QQuickRowLayout/SettingsButton".into(),
        None,
    );
    assert_eq!(entries[3], e3);
}

// ==========================================================================
// String-based parsing
// ==========================================================================

#[test]
fn parse_str_valid() {
    let yaml = r#"
- id: btn_a
  path: Win/BtnA
  description: "Button A"
- id: btn_b
  path: Win/BtnB
"#;
    let entries = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap();
    assert_eq!(entries.len(), 2);

    let e0 = MappingEntry::new("btn_a".into(), "Win/BtnA".into(), Some("Button A".into()));
    assert_eq!(entries[0], e0);

    let e1 = MappingEntry::new("btn_b".into(), "Win/BtnB".into(), None);
    assert_eq!(entries[1], e1);
}

#[test]
fn parse_str_empty_list() {
    let entries = parse_and_validate_mapping_str("[]", "test.yaml").unwrap();
    assert!(entries.is_empty());
}

// ==========================================================================
// Validation errors
// ==========================================================================

#[test]
fn missing_id_returns_error() {
    let err = parse_and_validate_mapping(&tests_data!("missing_id.yaml")).unwrap_err();
    assert!(
        matches!(
            &err,
            MappingError::MissingField { field, index, .. } if *field == "id" && *index == 1
        ),
        "got: {err:?}"
    );
}

#[test]
fn missing_path_returns_error() {
    let err = parse_and_validate_mapping(&tests_data!("missing_path.yaml")).unwrap_err();
    assert!(
        matches!(
            &err,
            MappingError::MissingField { field, index, .. } if *field == "path" && *index == 1
        ),
        "got: {err:?}"
    );
}

#[test]
fn invalid_id_returns_error() {
    let err = parse_and_validate_mapping(&tests_data!("invalid_id.yaml")).unwrap_err();
    assert!(
        matches!(
            &err,
            MappingError::InvalidId { id, index, .. } if id == "1bad_id" && *index == 1
        ),
        "got: {err:?}"
    );
}

#[test]
fn duplicate_id_returns_error() {
    let err = parse_and_validate_mapping(&tests_data!("duplicate_id.yaml")).unwrap_err();
    assert!(
        matches!(
            &err,
            MappingError::DuplicateId { id, first, duplicate, .. }
                if id == "login_button" && *first == 1 && *duplicate == 2
        ),
        "got: {err:?}"
    );
}

#[test]
fn invalid_path_empty_segment_returns_error() {
    let err = parse_and_validate_mapping(&tests_data!("invalid_path.yaml")).unwrap_err();
    assert!(
        matches!(&err, MappingError::EmptyPathSegment { index, .. } if *index == 1),
        "got: {err:?}"
    );
}

// ==========================================================================
// String-based validation edge cases
// ==========================================================================

#[test]
fn empty_id_string_returns_error() {
    let yaml = r#"
- id: ""
  path: Win/Btn
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::MissingField { field, .. } if *field == "id"),
        "got: {err:?}"
    );
}

#[test]
fn whitespace_only_id_returns_error() {
    let yaml = r#"
- id: "   "
  path: Win/Btn
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::MissingField { field, .. } if *field == "id"),
        "got: {err:?}"
    );
}

#[test]
fn empty_path_string_returns_error() {
    let yaml = r#"
- id: valid_id
  path: ""
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::EmptyEntryPath { .. }),
        "got: {err:?}"
    );
}

#[test]
fn path_leading_slash_returns_error() {
    let yaml = r#"
- id: my_btn
  path: /Win/Btn
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::EmptyPathSegment { .. }),
        "got: {err:?}"
    );
}

#[test]
fn path_trailing_slash_returns_error() {
    let yaml = r#"
- id: my_btn
  path: Win/Btn/
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::EmptyPathSegment { .. }),
        "got: {err:?}"
    );
}

#[test]
fn id_with_dash_returns_error() {
    let yaml = r#"
- id: my-btn
  path: Win/Btn
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::InvalidId { .. }),
        "got: {err:?}"
    );
}

#[test]
fn id_128_chars_is_ok() {
    let long_id = "a".repeat(128);
    let yaml = format!("- id: {}\n  path: Win/Btn\n", long_id);
    let entries = parse_and_validate_mapping_str(&yaml, "test.yaml").unwrap();
    assert_eq!(entries.len(), 1);
    assert_eq!(
        entries[0],
        MappingEntry::new(long_id, "Win/Btn".into(), None)
    );
}

#[test]
fn id_129_chars_returns_error() {
    let long_id = "a".repeat(129);
    let yaml = format!("- id: {}\n  path: Win/Btn\n", long_id);
    let err = parse_and_validate_mapping_str(&yaml, "test.yaml").unwrap_err();
    assert!(
        matches!(&err, MappingError::InvalidId { .. }),
        "got: {err:?}"
    );
}

#[test]
fn unknown_field_in_entry_returns_yaml_error() {
    let yaml = r#"
- id: btn
  path: Win/Btn
  unknown_field: oops
"#;
    let err = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap_err();
    assert!(matches!(err, MappingError::Yaml { .. }), "got: {err:?}");
}

#[test]
fn single_segment_path_is_valid() {
    let yaml = r#"
- id: root_widget
  path: MainWindow
"#;
    let entries = parse_and_validate_mapping_str(yaml, "test.yaml").unwrap();
    assert_eq!(
        entries[0],
        MappingEntry::new("root_widget".into(), "MainWindow".into(), None)
    );
}

#[test]
fn append_entries_preserves_existing_text() {
    let dir = tempfile::tempdir().unwrap();
    let path = dir.path().join("mapping.yaml");
    std::fs::write(
        &path,
        "- id: existing\n  path: Win/Existing\n  description: \"Keep\"\n",
    )
    .unwrap();

    let new_entries = vec![MappingEntry::new(
        "new_btn".into(),
        "Win/NewButton".into(),
        Some("New Button".into()),
    )];
    append_mapping_entries(&path, &new_entries).unwrap();

    let content = std::fs::read_to_string(&path).unwrap();
    assert!(content.contains("- id: existing"));
    assert!(content.contains("- id: new_btn"));
    assert!(content.contains("\n\n- id: new_btn"));

    let parsed = parse_and_validate_mapping(&path).unwrap();
    assert_eq!(parsed.len(), 2);
}
