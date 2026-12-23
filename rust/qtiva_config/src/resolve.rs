use std::{
    collections::{BTreeMap, HashMap},
    path::PathBuf,
};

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
use qtiva_common::{IntentExtra, IntentExtraType, IntentExtraValue, Platform};

/// Reserved environment key prefix. Keys starting with this prefix
/// are used internally by qtiva and must not be set by the user.
const RESERVED_ENV_PREFIX: &str = "QTIVA_";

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

    validate_no_reserved_env_keys(&raw.env, "global env")?;

    let global_env = substitute_section(dotenv, &raw.env, None)?;

    let resolved_apps = resolve_copy_of_chains(CopyOfContext::App, &raw.apps)?;
    let mut apps = BTreeMap::new();
    for (id, raw_app) in &resolved_apps {
        apps.insert(id.clone(), resolve_app(id, raw_app, &global_env)?);
    }

    let record_profiles = resolve_record_section(raw.record.as_ref(), &global_env)?;
    let playback_profiles = resolve_playback_section(raw.playback.as_ref(), &global_env)?;

    Ok(ValidatedConfig {
        project_name: project_name.into(),
        unsafe_pack_libs_fallback: raw.unsafe_pack_libs_fallback,
        apps,
        record_profiles,
        playback_profiles,
    })
}

pub(crate) fn resolve_mapping_paths(
    raw: &RawConfig,
    dotenv: &BTreeMap<String, String>,
) -> Result<Vec<PathBuf>, ConfigError> {
    let global_env = substitute_section(dotenv, &raw.env, None)?;
    resolve_copy_of_chains(CopyOfContext::App, &raw.apps)?
        .iter()
        .map(|(id, app)| {
            let app_env = substitute_section(&global_env, &app.env, None)?;
            substitute_path(required_mapping(id, app)?, &app_env, None)
        })
        .collect()
}

// ==========================================================================
// Resolve individual app section
// ==========================================================================

fn required_mapping<'a>(id: &str, raw: &'a RawApp) -> Result<&'a str, ConfigError> {
    raw.mapping
        .as_deref()
        .ok_or_else(|| ConfigError::MissingAppField {
            app_id: id.into(),
            field: "mapping",
        })
}

fn resolve_app(
    id: &str,
    raw: &RawApp,
    global_env: &BTreeMap<String, String>,
) -> Result<ValidatedApp, ConfigError> {
    let mapping_str = required_mapping(id, raw)?;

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

    validate_no_reserved_env_keys(&raw.env, &format!("app '{id}' env"))?;

    let app_env = substitute_section(global_env, &raw.env, None)?;
    let mapping = substitute_path(mapping_str, &app_env, None)?;

    let mut profiles: BTreeMap<String, ValidatedProfile> = BTreeMap::new();
    for (name, raw_profile) in profiles_map {
        let profile = resolve_profile(id, name, raw_profile, &app_env, &raw.args)?;
        profiles.insert(name.clone(), profile);
    }

    Ok(ValidatedApp::new(mapping, profiles))
}

/// Parse a platform from a profile name (e.g. "linux", "macos-debug", "android-ndk25").
fn parse_platform_from_profile(app_id: &str, profile: &str) -> Result<Platform, ConfigError> {
    match Platform::from_profile(profile) {
        Some((platform, None)) => Ok(platform),
        Some((platform, Some(prefix))) => {
            if prefix == "-" {
                return Err(ConfigError::EmptyProfileSuffix {
                    app_id: app_id.into(),
                    profile: profile.into(),
                });
            }
            Ok(platform)
        }
        None => Err(ConfigError::UnknownProfilePlatform {
            app_id: app_id.into(),
            profile: profile.into(),
        }),
    }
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
            if raw.path.is_some() {
                invalid_fields.push("path");
            }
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
            if !raw.intent_extras.is_empty() {
                invalid_fields.push("intent_extras");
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

    validate_no_reserved_env_keys(&raw.env, &format!("app '{app_id}', profile '{name}' env"))?;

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

        let intent_extras = resolve_intent_extras(
            app_id,
            name,
            &raw.intent_extras,
            &profile_env,
            top_level_info,
        )?;

        let qt_libs_str =
            raw.qt_libs
                .as_deref()
                .ok_or_else(|| ConfigError::MissingProfileField {
                    app_id: app_id.into(),
                    profile: name.into(),
                    field: "qt_libs",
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
            intent_extras,
            qt_libs: substitute_path(qt_libs_str, &profile_env, top_level_info)?,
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

        let working_dir = raw
            .working_dir
            .as_deref()
            .map(|dir| substitute_launch_str(dir, &profile_env, top_level_info))
            .transpose()?
            .map(PathBuf::from);

        let qt_libs =
            substitute_opt_path(raw.qt_libs.as_deref(), &profile_env, Some((app_id, name)))?;

        // Profile args override app args; if empty - inherit.
        let args_src: &[String] = if raw.args.is_empty() {
            app_args
        } else {
            &raw.args
        };
        let args: Vec<String> = args_src
            .iter()
            .map(|a| substitute_launch_str(a, &profile_env, top_level_info))
            .collect::<Result<Vec<_>, _>>()?;

        ProfileKind::Desktop(DesktopProfile {
            path,
            working_dir,
            args,
            env: profile_env,
            qt_libs,
        })
    };

    Ok(ValidatedProfile { platform, kind })
}

// ==========================================================================
// Intent extras resolution (Android)
// ==========================================================================

/// Parse and validate intent extras from the raw YAML map.
fn resolve_intent_extras(
    app_id: &str,
    profile: &str,
    raw: &BTreeMap<String, serde_yaml::Value>,
    env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<Vec<IntentExtra>, ConfigError> {
    let mut extras = Vec::with_capacity(raw.len());

    for (key, yaml_value) in raw {
        let (extra_type, name) =
            IntentExtraType::from_key(key).ok_or_else(|| ConfigError::InvalidIntentExtraKey {
                app_id: app_id.into(),
                profile: profile.into(),
                key: key.clone(),
            })?;

        if name.is_empty() {
            return Err(ConfigError::InvalidIntentExtraKey {
                app_id: app_id.into(),
                profile: profile.into(),
                key: key.clone(),
            });
        }

        if name.starts_with(RESERVED_ENV_PREFIX) {
            return Err(ConfigError::ReservedIntentExtraName {
                app_id: app_id.into(),
                profile: profile.into(),
                name: name.into(),
            });
        }

        let value = parse_intent_extra_value(
            app_id,
            profile,
            key,
            extra_type,
            yaml_value,
            env,
            top_level_info,
        )?;

        extras.push(IntentExtra::new(extra_type, name.into(), value));
    }

    Ok(extras)
}

/// Parse and validate a single intent extra value against the expected type.
fn parse_intent_extra_value(
    app_id: &str,
    profile: &str,
    key: &str,
    extra_type: IntentExtraType,
    yaml_value: &serde_yaml::Value,
    env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<IntentExtraValue, ConfigError> {
    let type_mismatch = |expected: &str, actual: &str| -> ConfigError {
        ConfigError::IntentExtraTypeMismatch {
            app_id: app_id.into(),
            profile: profile.into(),
            key: key.into(),
            expected: expected.into(),
            actual: actual.into(),
        }
    };

    match extra_type {
        IntentExtraType::String => match yaml_value {
            serde_yaml::Value::String(s) => {
                let substituted = substitute_str(s, env, top_level_info)?;
                Ok(IntentExtraValue::String(substituted))
            }
            other => Err(type_mismatch("string", &yaml_type_name(other))),
        },

        IntentExtraType::Uri => match yaml_value {
            serde_yaml::Value::String(s) => {
                let substituted = substitute_str(s, env, top_level_info)?;
                Ok(IntentExtraValue::Uri(substituted))
            }
            other => Err(type_mismatch("URI string", &yaml_type_name(other))),
        },

        IntentExtraType::Bool => match yaml_value {
            serde_yaml::Value::Bool(b) => Ok(IntentExtraValue::Bool(*b)),
            other => Err(type_mismatch("bool", &yaml_type_name(other))),
        },

        IntentExtraType::Long => match yaml_value {
            serde_yaml::Value::Number(n) => {
                let val = n
                    .as_i64()
                    .ok_or_else(|| type_mismatch("long (i64)", &format!("number {n}")))?;
                Ok(IntentExtraValue::Long(val))
            }
            other => Err(type_mismatch("long (i64)", &yaml_type_name(other))),
        },

        IntentExtraType::Int => match yaml_value {
            serde_yaml::Value::Number(n) => {
                let val = n
                    .as_i64()
                    .ok_or_else(|| type_mismatch("int (i32)", &format!("number {n}")))?;
                let val = i32::try_from(val).map_err(|_| {
                    type_mismatch("int (i32)", &format!("number {val} (out of i32 range)"))
                })?;
                Ok(IntentExtraValue::Int(val))
            }
            other => Err(type_mismatch("int (i32)", &yaml_type_name(other))),
        },

        IntentExtraType::Float => match yaml_value {
            serde_yaml::Value::Number(n) => {
                let val = n
                    .as_f64()
                    .ok_or_else(|| type_mismatch("float", &format!("number {n}")))?;
                // Validate f32 range: not infinite after cast
                let f32_val = val as f32;
                if f32_val.is_infinite() && !val.is_infinite() {
                    return Err(type_mismatch(
                        "float (f32)",
                        &format!("number {val} (out of f32 range)"),
                    ));
                }
                Ok(IntentExtraValue::Float(f32_val.to_string()))
            }
            other => Err(type_mismatch("float", &yaml_type_name(other))),
        },

        IntentExtraType::StringArray => match yaml_value {
            serde_yaml::Value::Sequence(seq) => {
                let mut items = Vec::with_capacity(seq.len());
                for (i, item) in seq.iter().enumerate() {
                    match item {
                        serde_yaml::Value::String(s) => {
                            items.push(substitute_str(s, env, top_level_info)?);
                        }
                        other => {
                            return Err(type_mismatch(
                                &format!("string (element [{i}])"),
                                &yaml_type_name(other),
                            ));
                        }
                    }
                }
                Ok(IntentExtraValue::StringArray(items))
            }
            other => Err(type_mismatch("string array", &yaml_type_name(other))),
        },

        IntentExtraType::IntArray => match yaml_value {
            serde_yaml::Value::Sequence(seq) => {
                let mut items = Vec::with_capacity(seq.len());
                for (i, item) in seq.iter().enumerate() {
                    match item {
                        serde_yaml::Value::Number(n) => {
                            let val = n.as_i64().ok_or_else(|| {
                                type_mismatch(
                                    &format!("int (element [{i}])"),
                                    &format!("number {n}"),
                                )
                            })?;
                            let val = i32::try_from(val).map_err(|_| {
                                type_mismatch(
                                    &format!("int (element [{i}])"),
                                    &format!("number {val} (out of i32 range)"),
                                )
                            })?;
                            items.push(val);
                        }
                        other => {
                            return Err(type_mismatch(
                                &format!("int (element [{i}])"),
                                &yaml_type_name(other),
                            ));
                        }
                    }
                }
                Ok(IntentExtraValue::IntArray(items))
            }
            other => Err(type_mismatch("int array", &yaml_type_name(other))),
        },

        IntentExtraType::LongArray => match yaml_value {
            serde_yaml::Value::Sequence(seq) => {
                let mut items = Vec::with_capacity(seq.len());
                for (i, item) in seq.iter().enumerate() {
                    match item {
                        serde_yaml::Value::Number(n) => {
                            let val = n.as_i64().ok_or_else(|| {
                                type_mismatch(
                                    &format!("long (element [{i}])"),
                                    &format!("number {n}"),
                                )
                            })?;
                            items.push(val);
                        }
                        other => {
                            return Err(type_mismatch(
                                &format!("long (element [{i}])"),
                                &yaml_type_name(other),
                            ));
                        }
                    }
                }
                Ok(IntentExtraValue::LongArray(items))
            }
            other => Err(type_mismatch("long array", &yaml_type_name(other))),
        },
    }
}

/// Human-readable name for a serde_yaml::Value type (for error messages).
fn yaml_type_name(value: &serde_yaml::Value) -> String {
    match value {
        serde_yaml::Value::Null => "null".into(),
        serde_yaml::Value::Bool(b) => format!("bool ({b})"),
        serde_yaml::Value::Number(n) => format!("number ({n})"),
        serde_yaml::Value::String(s) => format!("string (\"{s}\")"),
        serde_yaml::Value::Sequence(_) => "sequence".into(),
        serde_yaml::Value::Mapping(_) => "mapping".into(),
        serde_yaml::Value::Tagged(_) => "tagged".into(),
    }
}

// ==========================================================================
// Reserved env key validation
// ==========================================================================

/// Reject environment keys that start with the reserved `QTIVA_` prefix.
fn validate_no_reserved_env_keys(
    env: &BTreeMap<String, String>,
    context: &str,
) -> Result<(), ConfigError> {
    for key in env.keys() {
        if key.starts_with(RESERVED_ENV_PREFIX) {
            return Err(ConfigError::ReservedEnvKey {
                key: key.clone(),
                context: context.into(),
            });
        }
    }
    Ok(())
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
                text_index_behavior: raw.text_index_behavior,
                generate_cycles: raw.generate_cycles,
                cycle_min_count: raw.cycle_min_count,
                platform_in_launch: raw.platform_in_launch,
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
                text_index_behavior: p.text_index_behavior.unwrap_or(raw.text_index_behavior),
                generate_cycles: p.generate_cycles.unwrap_or(raw.generate_cycles),
                cycle_min_count: p.cycle_min_count.unwrap_or(raw.cycle_min_count),
                platform_in_launch: p.platform_in_launch.unwrap_or(raw.platform_in_launch),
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
                step_delay: raw.step_delay,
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
                step_delay: rp.step_delay.unwrap_or(raw.step_delay),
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
                            qt_libs: inherit_opt_cloned!(
                                child_profile.qt_libs,
                                parent_profile.qt_libs
                            ),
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
                            intent_extras: inherit_vec!(
                                child_profile.intent_extras,
                                parent_profile.intent_extras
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
            text_index_behavior: inherit_opt!(self.text_index_behavior, parent.text_index_behavior),
            generate_cycles: inherit_opt!(self.generate_cycles, parent.generate_cycles),
            cycle_min_count: inherit_opt!(self.cycle_min_count, parent.cycle_min_count),
            platform_in_launch: inherit_opt!(self.platform_in_launch, parent.platform_in_launch),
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
            step_delay: inherit_opt!(self.step_delay, parent.step_delay),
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
