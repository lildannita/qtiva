use std::collections::BTreeMap;

use qtiva_common::Platform;
use qtiva_config::ValidatedApp;

/// Profiles of a single application, filtered for the current host
#[derive(Debug, Clone)]
struct AppCatalogEntry {
    pub app_id: String,
    pub desktop_profiles: Vec<String>,
    pub android_profiles: Vec<String>,
}

/// Catalog of applications available on the current host
#[derive(Debug, Clone)]
pub struct AppCatalog {
    entries: Vec<AppCatalogEntry>,
}

impl AppCatalog {
    /// Build catalog from validated apps.
    /// Keeps only profiles for: current host platform + Android.
    pub fn build(apps: &BTreeMap<String, ValidatedApp>) -> Self {
        let host = Platform::host();
        let mut entries = Vec::new();

        for (app_id, app) in apps {
            let mut desktop_profiles = Vec::new();
            let mut android_profiles = Vec::new();

            for (profile_key, profile) in app.profiles() {
                if profile.platform == host {
                    desktop_profiles.push(profile_key.clone());
                } else if profile.platform == Platform::Android {
                    android_profiles.push(profile_key.clone());
                }
            }

            if !desktop_profiles.is_empty() || !android_profiles.is_empty() {
                entries.push(AppCatalogEntry {
                    app_id: app_id.clone(),
                    desktop_profiles,
                    android_profiles,
                });
            }
        }

        Self { entries }
    }

    #[inline]
    pub fn apps_count(&self) -> usize {
        self.entries.len()
    }
    #[inline]
    pub fn app_id_at(&self, index: usize) -> &str {
        &self.entries.get(index).expect("index out of range").app_id
    }
    #[inline]
    pub fn profiles_count_for(&self, app_index: usize) -> (usize, usize) {
        let entry = self.entries.get(app_index).expect("index out of range");
        (entry.desktop_profiles.len(), entry.android_profiles.len())
    }
    #[inline]
    pub fn desktop_profile_at(&self, app_index: usize, profile_index: usize) -> &str {
        let desktop_profiles = &self
            .entries
            .get(app_index)
            .expect("index out of range")
            .desktop_profiles;
        &desktop_profiles
            .get(profile_index)
            .expect("index out of range")
    }
    #[inline]
    pub fn android_profile_at(&self, app_index: usize, profile_index: usize) -> &str {
        let android_profiles = &self
            .entries
            .get(app_index)
            .expect("index out of range")
            .desktop_profiles;
        &android_profiles
            .get(profile_index)
            .expect("index out of range")
    }
}
