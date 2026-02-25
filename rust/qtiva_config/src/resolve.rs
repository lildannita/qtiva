use std::collections::{BTreeMap, HashMap};
use std::path::PathBuf;

use crate::{
    env_subst,
    error::ConfigError,
    raw::{RawApp, RawConfig, RawProfile},
    validated::{
        AndroidProfile, DesktopProfile, Platform, ProfileKind, ValidatedApp, ValidatedConfig,
        ValidatedProfile,
    },
};

pub(crate) fn resolve(
    raw: RawConfig,
    dotenv: &BTreeMap<String, String>,
) -> Result<ValidatedConfig, ConfigError> {
    let project_name = raw.project.trim();
    if project_name.is_empty() {
        return Err(ConfigError::MissingField("project".into()));
    }
    if raw.apps.is_empty() {
        return Err(ConfigError::MissingField("apps".into()));
    }

    let global_env = resolve_env_section(dotenv, &raw.env, None)?;
    let resolved_apps = resolve_copy_of(&raw.apps)?;
    let mut apps = Vec::with_capacity(resolved_apps.len());
    for (id, raw_app) in &resolved_apps {
        apps.push(resolve_app(id, raw_app, &global_env)?);
    }

    Ok(ValidatedConfig {
        project_name: project_name.into(),
        apps,
    })
}

/// Resolve env section values. Values may reference earlier keys.
fn resolve_env_section(
    prev_level_env: &BTreeMap<String, String>,
    raw_env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<BTreeMap<String, String>, ConfigError> {
    let mut resolved = prev_level_env.clone();
    for (key, val) in raw_env {
        let substituted = env_subst::substitute(val, &resolved, top_level_info)?;
        resolved.insert(key.clone(), substituted);
    }
    Ok(resolved)
}

fn resolve_copy_of(apps: &BTreeMap<String, RawApp>) -> Result<Vec<(String, RawApp)>, ConfigError> {
    // Cache of already resolved apps to avoid re-resolving the same `copy_of` chains
    let mut memo: HashMap<String, RawApp> = HashMap::new();
    // Current DFS path (used to build a readable cycle chain like `A -> B -> C -> A`)
    let mut stack: Vec<String> = Vec::new();
    // Fast lookup: app_id -> index in `stack` if the node is currently being resolved
    // (this lets us detect cycles in O(1))
    let mut in_stack: HashMap<String, usize> = HashMap::new();

    fn resolve_one(
        id: &str,
        apps: &BTreeMap<String, RawApp>,
        memo: &mut HashMap<String, RawApp>,
        stack: &mut Vec<String>,
        in_stack: &mut HashMap<String, usize>,
    ) -> Result<RawApp, ConfigError> {
        // If we already resolved this app earlier, return the cached result
        if let Some(resolved) = memo.get(id) {
            return Ok(resolved.clone());
        }

        // If `id` is already on the current DFS stack, we found a cycle
        if let Some(&idx) = in_stack.get(id) {
            let mut cycle = stack[idx..].to_vec();
            cycle.push(id.to_string());
            return Err(ConfigError::CopyOfCircularChain {
                app_id: id.to_string(),
                chain: cycle.join(" -> "),
            });
        }

        // Fetch the raw app definition
        let app = apps.get(id).ok_or_else(||
            // TODO.later: скорее всего dead-code, т.к. в теории такой ситуации не может быть
            ConfigError::CopyOfNotFound {
                app_id: id.to_string(),
                parent_id: id.to_string(),
            })?;

        // Enter this node: push it onto the stack so we can detect cycles downstream
        in_stack.insert(id.to_string(), stack.len());
        stack.push(id.to_string());

        // Resolve parent (if any) and merge (parent as base + child overrides)
        let resolved = if let Some(parent_id) = &app.copy_of {
            let parent_id = parent_id.as_str();

            // Parent must exist
            if !apps.contains_key(parent_id) {
                return Err(ConfigError::CopyOfNotFound {
                    app_id: id.to_string(),
                    parent_id: parent_id.to_string(),
                });
            }

            // If parent is currently in the stack, we found a cycle
            if let Some(&idx) = in_stack.get(parent_id) {
                let mut cycle = stack[idx..].to_vec();
                cycle.push(parent_id.to_string());
                return Err(ConfigError::CopyOfCircularChain {
                    app_id: id.to_string(),
                    chain: cycle.join(" -> "),
                });
            }

            // Fully resolve the parent first (including its own `copy_of` chain),
            // then merge the child on top
            let parent_resolved = resolve_one(parent_id, apps, memo, stack, in_stack)?;
            merge_app(&parent_resolved, app)
        } else {
            // No inheritance: this app is already resolved as-is
            app.clone()
        };

        // Memoize the resolved app and return it
        stack.pop();
        in_stack.remove(id);

        memo.insert(id.to_string(), resolved.clone());
        Ok(resolved)
    }

    let mut result = Vec::with_capacity(apps.len());
    for (id, _) in apps.iter() {
        let resolved = resolve_one(id, apps, &mut memo, &mut stack, &mut in_stack)?;
        result.push((id.clone(), resolved));
    }

    Ok(result)
}

fn merge_app(parent: &RawApp, child: &RawApp) -> RawApp {
    let mapping = child.mapping.clone().or_else(|| parent.mapping.clone());

    // Args: child overrides if non-empty
    let args = if child.args.is_empty() {
        parent.args.clone()
    } else {
        child.args.clone()
    };

    // Env: merge, child wins on conflict
    let mut env = parent.env.clone();
    env.extend(child.env.clone());

    // Profiles: deep merge per profile name
    let profiles = match (&parent.profiles, &child.profiles) {
        (Some(pp), Some(cp)) => {
            let mut merged = pp.clone();
            for (name, child_profile) in cp {
                if let Some(parent_profile) = merged.get(name) {
                    merged.insert(name.clone(), merge_profile(parent_profile, child_profile));
                } else {
                    merged.insert(name.clone(), child_profile.clone());
                }
            }
            Some(merged)
        }
        (Some(p), None) => Some(p.clone()),
        (None, Some(c)) => Some(c.clone()),
        (None, None) => None,
    };

    RawApp {
        copy_of: None,
        mapping,
        args,
        env,
        profiles,
    }
}

fn merge_profile(parent: &RawProfile, child: &RawProfile) -> RawProfile {
    // Prefer child's value if present; otherwise inherit from parent
    // (`or_else` is lazy, so the parent's clone happens only when needed)
    let path = child.path.clone().or_else(|| parent.path.clone());
    let qt_libs = child.qt_libs.clone().or_else(|| parent.qt_libs.clone());
    let working_dir = child
        .working_dir
        .clone()
        .or_else(|| parent.working_dir.clone());

    // Args: child overrides if non-empty; otherwise inherit
    let args = if child.args.is_empty() {
        parent.args.clone()
    } else {
        child.args.clone()
    };

    // Env: merge, child wins on conflict
    let env = if child.env.is_empty() {
        parent.env.clone()
    } else if parent.env.is_empty() {
        child.env.clone()
    } else {
        let mut env = parent.env.clone();
        env.extend(child.env.clone());
        env
    };

    let apk = child.apk.clone().or_else(|| parent.apk.clone());
    let architecture = child
        .architecture
        .clone()
        .or_else(|| parent.architecture.clone());
    let device = child.device.clone().or_else(|| parent.device.clone());

    RawProfile {
        path,
        qt_libs,
        working_dir,
        args,
        env,
        apk,
        architecture,
        device,
    }
}

fn resolve_app(
    id: &str,
    raw: &RawApp,
    global_env: &BTreeMap<String, String>,
) -> Result<ValidatedApp, ConfigError> {
    let mapping_str = raw
        .mapping
        .as_ref()
        .ok_or_else(|| ConfigError::MissingAppField {
            app_id: id.into(),
            field: "mapping",
        })?;

    let profiles_map = raw
        .profiles
        .as_ref()
        .ok_or_else(|| ConfigError::MissingAppField {
            app_id: id.into(),
            field: "profiles",
        })?;
    if profiles_map.is_empty() {
        return Err(ConfigError::NoProfiles(id.into()));
    }

    let app_env = resolve_env_section(global_env, &raw.env, None)?;
    let mapping = PathBuf::from(env_subst::substitute(mapping_str, &app_env, None)?);

    let mut profiles: BTreeMap<String, ValidatedProfile> = BTreeMap::new();
    for (name, raw_profile) in profiles_map {
        let profile = resolve_profile(id, name, raw_profile, &app_env, &raw.args)?;
        profiles.insert(name.clone(), profile);
    }

    Ok(ValidatedApp {
        id: id.into(),
        mapping,
        profiles,
    })
}

fn resolve_profile(
    app_id: &str,
    name: &str,
    raw: &RawProfile,
    app_env: &BTreeMap<String, String>,
    app_args: &[String],
) -> Result<ValidatedProfile, ConfigError> {
    let platform = Platform::parse(app_id, name)?;

    // Validate that platform-specific fields are not mixed
    let mut invalid_fields: Vec<&'static str> = Vec::new();
    match platform {
        Platform::Android => {
            if raw.working_dir.is_some() {
                invalid_fields.push("working_dir");
            }
        }
        Platform::Linux | Platform::MacOS | Platform::Windows => {
            if raw.apk.is_some() {
                invalid_fields.push("apk");
            }
            if raw.architecture.is_some() {
                invalid_fields.push("architecture");
            }
            if raw.device.is_some() {
                invalid_fields.push("device");
            }
        }
    }

    if !invalid_fields.is_empty() {
        return Err(ConfigError::InvalidProfileFields {
            app_id: app_id.into(),
            profile: name.into(),
            platform: match platform {
                Platform::Android => "android".into(),
                _ => "desktop".into(),
            },
            fields: invalid_fields.join(", "),
        });
    }

    let profile_env = resolve_env_section(app_env, &raw.env, Some((app_id, name)))?;
    let subst = |s: &str| -> Result<String, ConfigError> {
        env_subst::substitute(s, &profile_env, Some((app_id, name)))
    };
    let subst_opt_path =
        |opt: &Option<String>| -> Result<Option<PathBuf>, ConfigError> {
            match opt.as_deref() {
                Some(s) => Ok(Some(PathBuf::from(subst(s)?))),
                None => Ok(None),
            }
        };

    let qt_libs = subst_opt_path(&raw.qt_libs)?;

    let kind = if platform == Platform::Android {
        let apk_str = raw
            .apk
            .as_ref()
            .ok_or_else(|| ConfigError::MissingProfileField {
                app_id: app_id.into(),
                profile: name.into(),
                field: "apk",
            })?;

        ProfileKind::Android(AndroidProfile {
            apk: PathBuf::from(subst(apk_str)?),
            architecture: raw
                .architecture
                .as_deref()
                .map(|s| subst(s))
                .transpose()?
                .unwrap_or_default(),
            device: raw
                .device
                .as_deref()
                .map(|s| subst(s))
                .transpose()?
                .unwrap_or_default(),
        })
    } else {
        let path_str = raw
            .path
            .as_ref()
            .ok_or_else(|| ConfigError::MissingProfileField {
                app_id: app_id.into(),
                profile: name.into(),
                field: "path",
            })?;

        // Profile args override app args; if empty - inherit.
        let args_src: &[String] = if raw.args.is_empty() { app_args } else { &raw.args };
        let args: Vec<String> = args_src
            .iter()
            .map(|a| subst(a))
            .collect::<Result<Vec<_>, _>>()?;

        ProfileKind::Desktop(DesktopProfile {
            path: PathBuf::from(subst(path_str)?),
            working_dir: subst_opt_path(&raw.working_dir)?,
            args,
            env: profile_env,
        })
    };

    Ok(ValidatedProfile {
        platform,
        kind,
        qt_libs,
    })
}
