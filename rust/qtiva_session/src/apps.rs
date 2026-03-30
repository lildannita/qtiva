use std::collections::BTreeMap;

use qtiva_common::Platform;
use qtiva_config::ValidatedApp;

/// Single entry: one profile of one application.
#[derive(Debug, Clone)]
pub struct AppProfileEntry {
    app_id: String,
    profile_key: String,
    platform: Platform,
}

impl AppProfileEntry {
    pub fn app_id(&self) -> &str {
        &self.app_id
    }
    pub fn profile_key(&self) -> &str {
        &self.profile_key
    }
    pub fn platform(&self) -> Platform {
        self.platform
    }
}

/// Flat catalog of all {app} + {profile} combinations from the config.
pub struct AppCatalog {
    entries: Vec<AppProfileEntry>,
    app_ids: Vec<String>,
}

impl AppCatalog {
    /// Build from Session's validated apps.
    pub fn build(apps: &BTreeMap<String, ValidatedApp>) -> Self {
        let mut entries = Vec::new();
        let mut app_ids = Vec::new();

        for (app_id, app) in apps {
            app_ids.push(app_id.clone());
            for (profile_key, profile) in app.profiles() {
                entries.push(AppProfileEntry {
                    app_id: app_id.clone(),
                    profile_key: profile_key.clone(),
                    platform: profile.platform,
                });
            }
        }

        Self { entries, app_ids }
    }

    #[inline]
    pub fn count(&self) -> usize {
        self.entries.len()
    }
    #[inline]
    pub fn app_profile_entry_at(&self, index: usize) -> &AppProfileEntry {
        &self.entries[index]
    }

    #[inline]
    pub fn app_ids_count(&self) -> usize {
        self.app_ids.len()
    }
    #[inline]
    pub fn app_id_at(&self, index: usize) -> &str {
        &self.app_ids[index]
    }
}
