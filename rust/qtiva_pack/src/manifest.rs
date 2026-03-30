use serde::Deserialize;
use std::path::Path;

use crate::error::PackError;
use qtiva_common::Platform;

/// Parsed content of a pack's `manifest.toml`.
#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct PackManifest {
    pub pack: PackSection,
}

#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct PackSection {
    pub id: String,
    #[serde(deserialize_with = "Platform::deserialize_platform")]
    pub platform: Platform,
    pub arch: String,
    pub qt_version: String,
    pub qt_major: u32,
    pub qt_minor: u32,
    #[serde(default)]
    pub qt_deps: Vec<String>,
    pub pack_version: String,
    pub core_version: String,
}

impl PackManifest {
    /// Read and parse a `manifest.toml` file.
    pub fn read(manifest_path: &Path) -> Result<Self, PackError> {
        let content =
            std::fs::read_to_string(manifest_path).map_err(|e| PackError::ManifestReadFailed {
                path: manifest_path.into(),
                source: e,
            })?;

        toml::from_str(&content).map_err(|e| PackError::ManifestParseFailed {
            path: manifest_path.into(),
            source: e,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_valid_manifest() {
        let toml_str = r#"
[pack]
id = "linux-x86_64-qt68"
platform = "linux"
arch = "x86_64"
qt_version = "6.8.3"
qt_major = 6
qt_minor = 8
qt_deps = [
    "libQt6Core.so.6",
    "libQt6Gui.so.6",
    "libQt6Widgets.so.6"
]
pack_version = "0.1.0"
core_version = "0.2.0"
"#;
        let manifest: PackManifest = toml::from_str(toml_str).unwrap();
        assert_eq!(manifest.pack.id, "linux-x86_64-qt68");
        assert_eq!(manifest.pack.platform, Platform::Linux);
        assert_eq!(manifest.pack.arch, "x86_64");
        assert_eq!(manifest.pack.qt_major, 6);
        assert_eq!(manifest.pack.qt_minor, 8);
        assert_eq!(manifest.pack.qt_deps.len(), 3);
        assert_eq!(manifest.pack.qt_deps[0], "libQt6Core.so.6");
        assert_eq!(manifest.pack.qt_deps[1], "libQt6Gui.so.6");
        assert_eq!(manifest.pack.qt_deps[2], "libQt6Widgets.so.6");
        assert_eq!(manifest.pack.pack_version, "0.1.0");
        assert_eq!(manifest.pack.core_version, "0.2.0");
    }
}
