use std::{collections::BTreeMap, path::PathBuf};

use crate::ConfigError;

/// One directory for a whole qtiva run. The session puts the path in at launch.
pub const RUN_TMP_DIR: &str = "${qtiva:run_tmp_dir}";
/// A new directory for every script. The session puts the path in at launch.
pub const SCRIPT_TMP_DIR: &str = "${qtiva:script_tmp_dir}";

/// Substitute `${VAR}` placeholders in a string.
/// Lookup order:
/// 1. `env_map` (from the `env:` section of the config)
/// 2. System environment variables
///
/// `${qtiva:...}` stays as it is, only its name is checked.
fn substitute(
    input: &str,
    env_map: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<String, ConfigError> {
    let mut result = String::with_capacity(input.len());
    let mut chars = input.chars().peekable();

    while let Some(ch) = chars.next() {
        if ch == '$' && chars.peek() == Some(&'{') {
            chars.next(); // consume '{'

            let mut var_name = String::new();
            let mut closed = false;
            for c in chars.by_ref() {
                if c == '}' {
                    closed = true;
                    break;
                }
                var_name.push(c);
            }

            if !closed {
                return Err(ConfigError::UnclosedVar(var_name));
            }
            if var_name.is_empty() {
                return Err(ConfigError::EmptyVar);
            }

            if var_name.starts_with("qtiva:") {
                let marker = format!("${{{var_name}}}");
                if marker != RUN_TMP_DIR && marker != SCRIPT_TMP_DIR {
                    return Err(ConfigError::UnknownQtivaVar(marker));
                }
                result.push_str(&marker);
            } else if let Some(val) = env_map
                .get(&var_name)
                .cloned()
                .or_else(|| std::env::var(&var_name).ok())
            {
                result.push_str(&val);
            } else if let Some((app_id, profile)) = top_level_info {
                return Err(ConfigError::UnresolvedVar {
                    app_id: app_id.to_string(),
                    profile: profile.to_string(),
                    var_name,
                });
            } else {
                result.push_str("${");
                result.push_str(&var_name);
                result.push('}');
            }
        } else {
            result.push(ch);
        }
    }

    Ok(result)
}

pub(crate) fn substitute_str(
    raw: &str,
    env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<String, ConfigError> {
    let value = substitute(raw, env, top_level_info)?;
    if value.contains(RUN_TMP_DIR) || value.contains(SCRIPT_TMP_DIR) {
        return Err(ConfigError::QtivaVarNotAllowed(value));
    }
    Ok(value)
}

/// For the values the session completes at launch: `${qtiva:...}` is allowed.
pub(crate) fn substitute_launch_str(
    raw: &str,
    env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<String, ConfigError> {
    substitute(raw, env, top_level_info)
}

pub(crate) fn substitute_path(
    raw: &str,
    env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<PathBuf, ConfigError> {
    Ok(PathBuf::from(substitute_str(raw, env, top_level_info)?))
}

pub(crate) fn substitute_opt_path(
    raw: Option<&str>,
    env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<Option<PathBuf>, ConfigError> {
    match raw {
        Some(s) => Ok(Some(substitute_path(s, env, top_level_info)?)),
        None => Ok(None),
    }
}

pub(crate) fn substitute_section(
    prev_level_env: &BTreeMap<String, String>,
    raw_env: &BTreeMap<String, String>,
    top_level_info: Option<(&str, &str)>,
) -> Result<BTreeMap<String, String>, ConfigError> {
    let mut resolved = prev_level_env.clone();
    for (key, val) in raw_env {
        let substituted = substitute(val, &resolved, top_level_info)?;
        resolved.insert(key.clone(), substituted);
    }
    Ok(resolved)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn simple_substitution() {
        let mut env = BTreeMap::new();
        env.insert("FOO".into(), "/opt/foo".into());
        assert_eq!(
            substitute("${FOO}/bar", &env, None).unwrap(),
            "/opt/foo/bar"
        );
    }

    #[test]
    fn unresolved_left_as_is() {
        assert_eq!(
            substitute("${MISSING}/bar", &BTreeMap::new(), None).unwrap(),
            "${MISSING}/bar"
        );
    }

    #[test]
    fn unresolved_left_as_is_for_top_level() {
        let result = substitute(
            "${MISSING}/bar",
            &BTreeMap::new(),
            Some(("app".into(), "profile".into())),
        );
        let err = result.unwrap_err();
        assert!(matches!(
            err,
            ConfigError::UnresolvedVar { app_id, profile, var_name }
                if app_id == "app" && profile == "profile" && var_name == "MISSING"
        ));
    }
    #[test]
    fn empty_var_name() {
        let result = substitute("${}/bar", &BTreeMap::new(), None);
        let err = result.unwrap_err();
        assert!(matches!(err, ConfigError::EmptyVar));
    }

    #[test]
    fn no_placeholders() {
        assert_eq!(
            substitute("/opt/foo/bar", &BTreeMap::new(), None).unwrap(),
            "/opt/foo/bar"
        );
    }

    #[test]
    fn multiple_vars() {
        let mut env = BTreeMap::new();
        env.insert("A".into(), "aaa".into());
        env.insert("B".into(), "bbb".into());
        assert_eq!(substitute("${A}/${B}", &env, None).unwrap(), "aaa/bbb");
    }

    #[test]
    fn system_env_fallback() {
        let env = BTreeMap::new();
        // PATH should exist on any system
        let result = substitute("${PATH}", &env, None).unwrap();
        assert_ne!(result, "${PATH}");
    }

    #[test]
    fn config_env_takes_priority_over_system() {
        let mut env = BTreeMap::new();
        env.insert("PATH".into(), "/custom".into());
        assert_eq!(substitute("${PATH}", &env, None).unwrap(), "/custom");
    }

    #[test]
    fn unclosed_var() {
        let result = substitute("${FOO", &BTreeMap::new(), None);
        let err = result.unwrap_err();
        assert!(matches!(err, ConfigError::UnclosedVar(ref name) if name == "FOO"));
    }

    #[test]
    fn unclosed_empty_var() {
        let result = substitute("${", &BTreeMap::new(), None);
        let err = result.unwrap_err();
        assert!(matches!(err, ConfigError::UnclosedVar(ref name) if name.is_empty()));
    }
}
