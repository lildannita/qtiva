use std::path::Path;

use qtiva_mapping::parse_and_validate_mapping;

#[test]
fn empty_path_returns_error() {
    assert!(parse_and_validate_mapping(&Path::new("")).is_err());
}

#[test]
fn nonempty_path_returns_ok() {
    let result = parse_and_validate_mapping(&Path::new("mappings").join("test.yaml"));
    assert!(result.is_ok());
    assert_eq!(result.unwrap().len(), 0);
}
