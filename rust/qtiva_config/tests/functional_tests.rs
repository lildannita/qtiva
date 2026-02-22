use std::path::Path;

use qtiva_config::parse_and_validate_config;

#[test]
fn empty_path_returns_error() {
    let result = parse_and_validate_config(&Path::new(""));
    assert!(result.is_err());
}

#[test]
fn nonempty_path_returns_ok() {
    let result = parse_and_validate_config(&Path::new("some").join("path.yml"));
    assert!(result.is_ok());
    let config = result.unwrap();
    assert!(config.project_name().contains("some/path.yml"));
}
