use std::collections::{BTreeMap, HashMap};

use crate::{
    env_subst::*,
    error::ConfigError,
    raw::{
        RawApp, RawConfig, RawPlaybackProfile, RawPlaybackSection, RawProfile, RawRecordProfile,
        RawRecordSection,
    },
    validated::{
        AndroidProfile, DesktopProfile, ProfileKind, ValidatedApp, ValidatedConfig,
        ValidatedPlaybackProfile, ValidatedProfile, ValidatedRecordProfile,
    },
};
use qtiva_common::Platform;

// ==========================================================================
// Top-level resolver
// ==========================================================================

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

    let global_env = substitute_section(dotenv, &raw.env, None)?;

    let resolved_apps = resolve_copy_of_chains(CopyOfContext::App, &raw.apps)?;
    let mut apps = Vec::with_capacity(resolved_apps.len());
    for (id, raw_app) in &resolved_apps {
        apps.push(resolve_app(id, raw_app, &global_env)?);
    }

    let record_profiles = resolve_record_section(raw.record.as_ref(), &global_env)?;
    let playback_profiles = resolve_playback_section(raw.playback.as_ref(), &global_env)?;

    Ok(ValidatedConfig {
        project_name: project_name.into(),
        apps,
        record_profiles,
        playback_profiles,
    })
}

// ==========================================================================
// Resolve individual app section
// ==========================================================================

fn resolve_app(
    id: &str,
    raw: &RawApp,
    global_env: &BTreeMap<String, String>,
) -> Result<ValidatedApp, ConfigError> {
    let mapping_str = raw
        .mapping
        .as_deref()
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

    let app_env = substitute_section(global_env, &raw.env, None)?;
    let mapping = substitute_path(mapping_str, &app_env, None)?;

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

/// Parse a platform from a profile name (e.g. "linux", "macos-debug", "android-ndk25").
fn parse_platform_from_profile(app_id: &str, profile: &str) -> Result<Platform, ConfigError> {
    for platform in Platform::all() {
        let prefix = platform.as_ref();

        if profile == prefix {
            return Ok(platform);
        }

        if let Some(rest) = profile.strip_prefix(prefix) {
            if !rest.starts_with('-') {
                continue;
            }
            if rest == "-" {
                return Err(ConfigError::EmptyProfileSuffix {
                    app_id: app_id.into(),
                    profile: profile.into(),
                });
            }
            return Ok(platform);
        }
    }

    Err(ConfigError::UnknownProfilePlatform {
        app_id: app_id.into(),
        profile: profile.into(),
    })
}

fn resolve_profile(
    app_id: &str,
    name: &str,
    raw: &RawProfile,
    app_env: &BTreeMap<String, String>,
    app_args: &[String],
) -> Result<ValidatedProfile, ConfigError> {
    let platform = parse_platform_from_profile(app_id, name)?;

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

    let top_level_info = Some((app_id, name));
    let profile_env = substitute_section(app_env, &raw.env, top_level_info)?;

    let subst = |s: &str| -> Result<String, ConfigError> {
        substitute_str(s, &profile_env, top_level_info)
    };
    let kind = if platform == Platform::Android {
        let apk_str = raw
            .apk
            .as_deref()
            .ok_or_else(|| ConfigError::MissingProfileField {
                app_id: app_id.into(),
                profile: name.into(),
                field: "apk",
            })?;
        ProfileKind::Android(AndroidProfile {
            apk: substitute_path(apk_str, &profile_env, top_level_info)?,
            architecture: raw
                .architecture
                .as_deref()
                .map(subst)
                .transpose()?
                .unwrap_or_default(),
            device: raw
                .device
                .as_deref()
                .map(subst)
                .transpose()?
                .unwrap_or_default(),
        })
    } else {
        let path_str = raw
            .path
            .as_deref()
            .ok_or_else(|| ConfigError::MissingProfileField {
                app_id: app_id.into(),
                profile: name.into(),
                field: "path",
            })?;
        let path = substitute_path(path_str, &profile_env, Some((app_id, name)))?;

        let working_dir = substitute_opt_path(
            raw.working_dir.as_deref(),
            &profile_env,
            Some((app_id, name)),
        )?;

        // Profile args override app args; if empty - inherit.
        let args_src: &[String] = if raw.args.is_empty() {
            app_args
        } else {
            &raw.args
        };
        let args: Vec<String> = args_src
            .iter()
            .map(|a| subst(a))
            .collect::<Result<Vec<_>, _>>()?;

        ProfileKind::Desktop(DesktopProfile {
            path,
            working_dir,
            args,
            env: profile_env,
        })
    };

    Ok(ValidatedProfile { platform, kind })
}

// ==========================================================================
// Record section resolution
// ==========================================================================

fn resolve_record_section(
    raw: Option<&RawRecordSection>,
    global_env: &BTreeMap<String, String>,
) -> Result<BTreeMap<String, ValidatedRecordProfile>, ConfigError> {
    let Some(raw) = raw else {
        return Ok(BTreeMap::new());
    };

    // Validate profile names: must start with "record-"
    for name in raw.profiles.keys() {
        validate_section_profile_name("record", name)?;
    }

    // Resolve copy_of chains for record profiles
    let resolved_raw =
        resolve_copy_of_chains(CopyOfContext::Section { section: "record" }, &raw.profiles)?;
    let mut profiles: BTreeMap<String, ValidatedRecordProfile> = BTreeMap::new();

    // Implicit default profile "record"
    if let Some(output_dir) = substitute_opt_path(raw.output_dir.as_deref(), global_env, None)? {
        profiles.insert(
            "record".into(),
            ValidatedRecordProfile {
                output_dir,
                script_template: substitute_str(&raw.script_template, global_env, None)?,
                indent_width: raw.indent_width,
                block_comment_min_count: raw.block_comment_min_count,
                duplicate_mouse_event: raw.duplicate_mouse_event,
                text_index_behavior: raw.text_index_behavior,
                generate_cycles: raw.generate_cycles,
                cycle_min_count: raw.cycle_min_count,
            },
        );
    }

    // Named profiles
    for (name, p) in &resolved_raw {
        let output_dir_raw = p
            .output_dir
            .as_deref()
            .or(raw.output_dir.as_deref())
            .ok_or_else(|| ConfigError::MissingSectionProfileRequiredField {
                section: "record".into(),
                profile: name.clone(),
                field: "output_dir".into(),
            })?;
        let output_dir = substitute_path(output_dir_raw, global_env, None)?;

        let script_template_raw = p
            .script_template
            .as_deref()
            .unwrap_or(raw.script_template.as_str());
        let script_template = substitute_str(script_template_raw, global_env, None)?;

        profiles.insert(
            name.clone(),
            ValidatedRecordProfile {
                output_dir,
                script_template,
                indent_width: p.indent_width.unwrap_or(raw.indent_width),
                block_comment_min_count: p
                    .block_comment_min_count
                    .unwrap_or(raw.block_comment_min_count),
                duplicate_mouse_event: p.duplicate_mouse_event.unwrap_or(raw.duplicate_mouse_event),
                text_index_behavior: p.text_index_behavior.unwrap_or(raw.text_index_behavior),
                generate_cycles: p.generate_cycles.unwrap_or(raw.generate_cycles),
                cycle_min_count: p.cycle_min_count.unwrap_or(raw.cycle_min_count),
            },
        );
    }

    Ok(profiles)
}

// ==========================================================================
// Playback section resolution
// ==========================================================================

fn resolve_playback_section(
    raw: Option<&RawPlaybackSection>,
    global_env: &BTreeMap<String, String>,
) -> Result<BTreeMap<String, ValidatedPlaybackProfile>, ConfigError> {
    let Some(raw) = raw else {
        return Ok(BTreeMap::new());
    };

    // Validate profile names: must start with "playback-"
    for name in raw.profiles.keys() {
        validate_section_profile_name("playback", name)?;
    }

    // Resolve copy_of chains for playback profiles
    let resolved_raw = resolve_copy_of_chains(
        CopyOfContext::Section {
            section: "playback",
        },
        &raw.profiles,
    )?;
    let mut profiles: BTreeMap<String, ValidatedPlaybackProfile> = BTreeMap::new();

    // Implicit default profile "playback"
    if !raw.scripts.is_empty() {
        let screenshot_dir = substitute_opt_path(raw.screenshot_dir.as_deref(), global_env, None)?;
        let scripts = raw
            .scripts
            .iter()
            .map(|s| substitute_path(s, global_env, None))
            .collect::<Result<Vec<_>, _>>()?;

        profiles.insert(
            "playback".into(),
            ValidatedPlaybackProfile {
                timeout: raw.timeout,
                show_elapsed: raw.show_elapsed,
                show_app_log: raw.show_app_log,
                target_platform: raw.target_platform,
                screenshot_dir,
                scripts,
            },
        );
    }

    // Named profiles
    for (name, rp) in &resolved_raw {
        let scripts_src: &[String] = if rp.scripts.is_empty() {
            &raw.scripts
        } else {
            &rp.scripts
        };

        if scripts_src.is_empty() {
            return Err(ConfigError::MissingSectionProfileRequiredField {
                section: "playback".into(),
                profile: name.clone(),
                field: "scripts".into(),
            });
        }

        let screenshot_dir_raw = rp
            .screenshot_dir
            .as_deref()
            .or(raw.screenshot_dir.as_deref());
        let screenshot_dir = substitute_opt_path(screenshot_dir_raw, global_env, None)?;
        let scripts = scripts_src
            .iter()
            .map(|s| substitute_path(s, global_env, None))
            .collect::<Result<Vec<_>, _>>()?;

        profiles.insert(
            name.clone(),
            ValidatedPlaybackProfile {
                timeout: rp.timeout.unwrap_or(raw.timeout),
                show_elapsed: rp.show_elapsed.unwrap_or(raw.show_elapsed),
                show_app_log: rp.show_app_log.unwrap_or(raw.show_app_log),
                target_platform: rp.target_platform.or(raw.target_platform),
                screenshot_dir,
                scripts,
            },
        );
    }

    Ok(profiles)
}

// ============================================================================
// Section profile name validation
// ============================================================================

fn validate_section_profile_name(section: &str, name: &str) -> Result<(), ConfigError> {
    let prefix = format!("{}-", section);
    if !name.starts_with(&prefix) {
        return Err(ConfigError::InvalidSectionProfileName {
            section: section.into(),
            profile: name.into(),
            prefix: prefix.clone(),
        });
    }
    let suffix = &name[prefix.len()..];
    if suffix.is_empty() {
        return Err(ConfigError::EmptySectionProfileSuffix {
            section: section.into(),
            profile: name.into(),
            prefix,
        });
    }
    Ok(())
}

// ============================================================================
// Generic `copy_of` resolution
// ============================================================================

#[derive(Clone, Copy)]
enum CopyOfContext<'a> {
    App,
    Section { section: &'a str },
}

impl<'a> CopyOfContext<'a> {
    fn not_found(self, id: &str, parent: &str) -> ConfigError {
        match self {
            CopyOfContext::App => ConfigError::CopyOfNotFound {
                app_id: id.to_string(),
                parent_id: parent.to_string(),
            },
            CopyOfContext::Section { section } => ConfigError::SectionCopyOfNotFound {
                section: section.to_string(),
                profile: id.to_string(),
                parent: parent.to_string(),
            },
        }
    }

    fn circular(self, id: &str, chain: String) -> ConfigError {
        match self {
            CopyOfContext::App => ConfigError::CopyOfCircularChain {
                app_id: id.to_string(),
                chain,
            },
            CopyOfContext::Section { section } => ConfigError::SectionCopyOfCircularChain {
                section: section.to_string(),
                profile: id.to_string(),
                chain,
            },
        }
    }
}

macro_rules! inherit_opt {
    ($child:expr, $parent:expr) => {
        $child.or($parent)
    };
}

macro_rules! inherit_opt_cloned {
    ($child:expr, $parent:expr) => {
        $child.clone().or_else(|| $parent.clone())
    };
}

macro_rules! inherit_vec {
    ($child:expr, $parent:expr) => {
        if $child.is_empty() {
            $parent.clone()
        } else {
            $child.clone()
        }
    };
}

macro_rules! merged_env {
    ($child:expr, $parent:expr) => {{
        let mut env = $parent.clone();
        env.extend($child.clone());
        env
    }};
}

trait CopyOfMerge: Clone {
    fn copy_of(&self) -> Option<&str>;
    fn merge_over(&self, parent: &Self) -> Self;
}

impl CopyOfMerge for RawApp {
    fn copy_of(&self) -> Option<&str> {
        self.copy_of.as_deref()
    }

    fn merge_over(&self, parent: &Self) -> Self {
        // Profiles: deep merge per profile name
        let profiles = match (&parent.profiles, &self.profiles) {
            (Some(pp), Some(cp)) => {
                let mut merged = pp.clone();
                for (name, child_profile) in cp {
                    if let Some(parent_profile) = merged.get(name) {
                        let merged_profile = RawProfile {
                            path: inherit_opt_cloned!(child_profile.path, parent_profile.path),
                            env: merged_env!(child_profile.env, parent_profile.env),
                            working_dir: inherit_opt_cloned!(
                                child_profile.working_dir,
                                parent_profile.working_dir
                            ),
                            args: inherit_vec!(child_profile.args, parent_profile.args),
                            apk: inherit_opt_cloned!(child_profile.apk, parent_profile.apk),
                            architecture: inherit_opt_cloned!(
                                child_profile.architecture,
                                parent_profile.architecture
                            ),
                            device: inherit_opt_cloned!(
                                child_profile.device,
                                parent_profile.device
                            ),
                        };
                        merged.insert(name.clone(), merged_profile);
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
            mapping: inherit_opt_cloned!(self.mapping, parent.mapping),
            args: inherit_vec!(self.args, parent.args),
            env: merged_env!(self.env, parent.env),
            profiles,
        }
    }
}

impl CopyOfMerge for RawRecordProfile {
    fn copy_of(&self) -> Option<&str> {
        self.copy_of.as_deref()
    }

    fn merge_over(&self, parent: &Self) -> Self {
        RawRecordProfile {
            copy_of: None,
            output_dir: inherit_opt_cloned!(self.output_dir, parent.output_dir),
            script_template: inherit_opt_cloned!(self.script_template, parent.script_template),
            indent_width: inherit_opt!(self.indent_width, parent.indent_width),
            block_comment_min_count: inherit_opt!(
                self.block_comment_min_count,
                parent.block_comment_min_count
            ),
            duplicate_mouse_event: inherit_opt!(
                self.duplicate_mouse_event,
                parent.duplicate_mouse_event
            ),
            text_index_behavior: inherit_opt!(self.text_index_behavior, parent.text_index_behavior),
            generate_cycles: inherit_opt!(self.generate_cycles, parent.generate_cycles),
            cycle_min_count: inherit_opt!(self.cycle_min_count, parent.cycle_min_count),
        }
    }
}

impl CopyOfMerge for RawPlaybackProfile {
    fn copy_of(&self) -> Option<&str> {
        self.copy_of.as_deref()
    }

    fn merge_over(&self, parent: &Self) -> Self {
        RawPlaybackProfile {
            copy_of: None,
            timeout: inherit_opt!(self.timeout, parent.timeout),
            show_elapsed: inherit_opt!(self.show_elapsed, parent.show_elapsed),
            show_app_log: inherit_opt!(self.show_app_log, parent.show_app_log),
            screenshot_dir: inherit_opt_cloned!(self.screenshot_dir, parent.screenshot_dir),
            target_platform: inherit_opt!(self.target_platform, parent.target_platform),
            scripts: inherit_vec!(self.scripts, parent.scripts),
        }
    }
}

fn resolve_copy_of_chains<T: CopyOfMerge>(
    ctx: CopyOfContext<'_>,
    items: &BTreeMap<String, T>,
) -> Result<Vec<(String, T)>, ConfigError> {
    // Cache of already resolved items to avoid re-resolving the same `copy_of` chains
    let mut memo: HashMap<String, T> = HashMap::new();
    // Current DFS path (used to build a readable cycle chain like `A -> B -> C -> A`)
    let mut stack: Vec<String> = Vec::new();
    // Fast lookup: app_id -> index in `stack` if the node is currently being resolved
    // (this lets us detect cycles in O(1))
    let mut in_stack: HashMap<String, usize> = HashMap::new();

    fn resolve_one<T: CopyOfMerge>(
        ctx: CopyOfContext<'_>,
        id: &str,
        items: &BTreeMap<String, T>,
        memo: &mut HashMap<String, T>,
        stack: &mut Vec<String>,
        in_stack: &mut HashMap<String, usize>,
    ) -> Result<T, ConfigError> {
        // If we already resolved this item earlier, return the cached result
        if let Some(resolved) = memo.get(id) {
            return Ok(resolved.clone());
        }

        // If `id` is already on the current DFS stack, we found a cycle
        if let Some(&idx) = in_stack.get(id) {
            let mut cycle = stack[idx..].to_vec();
            cycle.push(id.to_string());
            return Err(ctx.circular(id, cycle.join(" -> ")));
        }

        // Fetch the raw item definition
        let item = items.get(id).ok_or_else(|| ctx.not_found(id, id))?;

        // Enter this node: push it onto the stack so we can detect cycles downstream
        in_stack.insert(id.to_string(), stack.len());
        stack.push(id.to_string());

        // Resolve parent (if any) and merge (parent as base + child overrides)
        let resolved = if let Some(parent_id) = item.copy_of() {
            // Parent must exist
            if !items.contains_key(parent_id) {
                return Err(ctx.not_found(id, parent_id));
            }

            // If parent is currently in the stack, we found a cycle
            if let Some(&idx) = in_stack.get(parent_id) {
                let mut cycle = stack[idx..].to_vec();
                cycle.push(parent_id.to_string());
                return Err(ctx.circular(id, cycle.join(" -> ")));
            }

            // Fully resolve the parent first (including its own `copy_of` chain),
            // then merge the child on top
            let parent_resolved = resolve_one(ctx, parent_id, items, memo, stack, in_stack)?;
            item.merge_over(&parent_resolved)
        } else {
            // No inheritance: this app is already resolved as-is
            item.clone()
        };

        // Memoize the resolved app and return it
        stack.pop();
        in_stack.remove(id);
        memo.insert(id.to_string(), resolved.clone());

        Ok(resolved)
    }

    let mut result = Vec::with_capacity(items.len());
    for id in items.keys() {
        let resolved = resolve_one(ctx, id, items, &mut memo, &mut stack, &mut in_stack)?;
        result.push((id.clone(), resolved));
    }
    Ok(result)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ok_profiles() {
        assert_eq!(
            parse_platform_from_profile("app", "linux").unwrap(),
            Platform::Linux
        );
        assert_eq!(
            parse_platform_from_profile("app", "macos").unwrap(),
            Platform::MacOS
        );
        assert_eq!(
            parse_platform_from_profile("app", "windows").unwrap(),
            Platform::Windows
        );
        assert_eq!(
            parse_platform_from_profile("app", "android").unwrap(),
            Platform::Android
        );

        assert_eq!(
            parse_platform_from_profile("app", "linux-x86_64").unwrap(),
            Platform::Linux
        );
        assert_eq!(
            parse_platform_from_profile("app", "macos-arm64").unwrap(),
            Platform::MacOS
        );
        assert_eq!(
            parse_platform_from_profile("app", "windows-msvc").unwrap(),
            Platform::Windows
        );
        assert_eq!(
            parse_platform_from_profile("app", "android-ndk25").unwrap(),
            Platform::Android
        );
    }

    #[test]
    fn err_profiles() {
        for name in ["linux-", "macos-", "windows-", "android-"] {
            let err = parse_platform_from_profile("app", name).unwrap_err();
            assert!(matches!(
                err,
                ConfigError::EmptyProfileSuffix { ref app_id, ref profile }
                if app_id == "app" && profile == name
            ));
        }

        for name in ["linuxx86_64", "macosarm64", "windowsmsvc", "androidndk"] {
            let err = parse_platform_from_profile("app", name).unwrap_err();
            assert!(matches!(
                err,
                ConfigError::UnknownProfilePlatform { ref app_id, ref profile }
                if app_id == "app" && profile == name
            ));
        }

        let err = parse_platform_from_profile("app", "ios").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::UnknownProfilePlatform { ref app_id, ref profile }
            if app_id == "app" && profile == "ios"
        ));

        let err = parse_platform_from_profile("app", "freebsd-x86_64").unwrap_err();
        assert!(matches!(
            err,
            ConfigError::UnknownProfilePlatform { ref app_id, ref profile }
            if app_id == "app" && profile == "freebsd-x86_64"
        ));
    }
}
