//! A qtiva build directory (`QTIVA_BUILD_DIR`) for integration tests that need built test
//! apps and agent packs. A dev-dependency only.
//!
//! Tests name Qt versions by major.minor ("6.8"). The full version is a build directory
//! name (`test_apps/qt-6.8.5/...`) and comes from `qtiva_qt_installs.json` of the build:
//! the installation the build used for that major.minor, platform and arch.

use std::path::PathBuf;

pub struct BuildDir {
    root: PathBuf,
    targets: Vec<serde_json::Value>,
}

impl BuildDir {
    pub fn from_env() -> Self {
        let root =
            PathBuf::from(std::env::var("QTIVA_BUILD_DIR").expect("QTIVA_BUILD_DIR is not set"));
        let installs_file = root.join("qtiva_qt_installs.json");
        let text = std::fs::read_to_string(&installs_file)
            .unwrap_or_else(|e| panic!("cannot read {}: {e}", installs_file.display()));
        let json: serde_json::Value = serde_json::from_str(&text)
            .unwrap_or_else(|e| panic!("cannot parse {}: {e}", installs_file.display()));
        let targets = json["targets"]
            .as_array()
            .unwrap_or_else(|| panic!("no \"targets\" in {}", installs_file.display()))
            .clone();
        Self { root, targets }
    }

    pub fn packs(&self) -> PathBuf {
        self.root.join("packs")
    }

    /// `test_apps` with one `qt-{full version}` directory per built Qt
    pub fn test_apps_root(&self) -> PathBuf {
        self.root.join("test_apps")
    }

    /// `test_apps/qt-{full version}/{platform}-{arch}` of the installation the build used
    pub fn test_apps(&self, qt: &str, platform: &str, arch: &str) -> PathBuf {
        let dir = self.find_test_apps(qt, platform, arch).unwrap_or_else(|| {
            panic!(
                "the build at {} has no Qt {qt} for {platform}-{arch}",
                self.root.display()
            )
        });
        assert!(
            dir.is_dir(),
            "{} does not exist: build the test apps",
            dir.display()
        );
        dir
    }

    /// As `test_apps`, but `None` if the build has no such Qt
    pub fn find_test_apps(&self, qt: &str, platform: &str, arch: &str) -> Option<PathBuf> {
        let prefix = format!("{qt}.");
        let version = self
            .targets
            .iter()
            .find(|t| {
                t["skip"].as_str() == Some("")
                    && t["platform"].as_str() == Some(platform)
                    && t["arch"].as_str() == Some(arch)
                    && t["version"]
                        .as_str()
                        .is_some_and(|v| v.starts_with(&prefix))
            })
            .and_then(|t| t["version"].as_str())?;
        Some(
            self.test_apps_root()
                .join(format!("qt-{version}"))
                .join(format!("{platform}-{arch}")),
        )
    }
}
