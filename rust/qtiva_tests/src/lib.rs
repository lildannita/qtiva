#[macro_export]
macro_rules! tests_data {
    ($rel:expr) => {{
        std::path::PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("tests")
            .join("data")
            .join($rel)
    }};
}
