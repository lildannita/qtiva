use crate::{error::ConfigError, validated::ParsedArgs};
use qtiva_common::LaunchMode;

/// Parse CLI arguments.
///
/// Expected usage: `qtiva <config.yml> --record[-<profile>] | --playback[-<profile>]`
///
/// Order of arguments does not matter. The first non-flag argument is treated
/// as the config file path.
pub fn parse_args(args: &[String]) -> Result<ParsedArgs, ConfigError> {
    let mut config_path: Option<&str> = None;
    let mut mode: Option<LaunchMode> = None;

    for arg in args.iter().map(String::as_str) {
        let parsed_mode = try_parse_mode_arg(arg, "record", LaunchMode::Record)?
            .or(try_parse_mode_arg(arg, "playback", LaunchMode::Playback)?);
        if let Some(new_mode) = parsed_mode {
            if mode.is_some() {
                return Err(ConfigError::ConflictingModes);
            }
            mode = Some(new_mode);
            continue;
        }

        if arg.starts_with("--") {
            return Err(ConfigError::UnknownArgument(arg.to_string()));
        }
        if config_path.is_some() {
            return Err(ConfigError::UnknownArgument(arg.to_string()));
        }

        config_path = Some(arg);
    }

    let config_path = config_path.ok_or(ConfigError::NoConfigPath)?;
    let mode = mode.ok_or(ConfigError::NoMode)?;

    Ok(ParsedArgs {
        config_path: config_path.to_string(),
        mode,
    })
}

fn try_parse_mode_arg(
    arg: &str,
    profile: &str,
    make: impl FnOnce(String) -> LaunchMode,
) -> Result<Option<LaunchMode>, ConfigError> {
    let Some(rest) = arg.strip_prefix("--").and_then(|s| s.strip_prefix(profile)) else {
        return Ok(None);
    };

    let profile_name = if rest.is_empty() {
        profile.to_string()
    } else if let Some(suffix) = rest.strip_prefix('-') {
        if suffix.is_empty() {
            return Err(ConfigError::Usage);
        }
        format!("{profile}-{suffix}")
    } else {
        return Err(ConfigError::UnknownArgument(arg.to_string()));
    };

    Ok(Some(make(profile_name)))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn args(strs: &[&str]) -> Vec<String> {
        strs.iter().map(|s| s.to_string()).collect()
    }

    #[test]
    fn ok_args() {
        let parsed = parse_args(&args(&["config.yml", "--record"])).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Record("record".into()));

        let parsed = parse_args(&args(&["config.yml", "--record-ci"])).unwrap();
        assert_eq!(parsed.mode, LaunchMode::Record("record-ci".into()));

        let parsed = parse_args(&args(&["config.yml", "--playback"])).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Playback("playback".into()));

        let parsed = parse_args(&args(&["--playback-smoke", "config.yml"])).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Playback("playback-smoke".into()));

        let parsed = parse_args(&args(&["--record-local", "/path/to/config.yml"])).unwrap();
        assert_eq!(parsed.config_path, "/path/to/config.yml");
        assert_eq!(parsed.mode, LaunchMode::Record("record-local".into()));
    }

    #[test]
    fn err_args() {
        let err = parse_args(&args(&["config.yml", "--record", "--playback"])).unwrap_err();
        assert!(matches!(err, ConfigError::ConflictingModes));

        let err = parse_args(&args(&["--record"])).unwrap_err();
        assert!(matches!(err, ConfigError::NoConfigPath));

        let err = parse_args(&args(&["config.yml"])).unwrap_err();
        assert!(matches!(err, ConfigError::NoMode));

        let err = parse_args(&args(&[])).unwrap_err();
        assert!(matches!(
            err,
            ConfigError::NoConfigPath | ConfigError::NoMode
        ));

        let err = parse_args(&args(&["config.yml", "--record", "--verbose"])).unwrap_err();
        assert!(matches!(err, ConfigError::UnknownArgument(_)));

        let err = parse_args(&args(&["config.yml", "--record-"])).unwrap_err();
        assert!(matches!(err, ConfigError::Usage));

        let err = parse_args(&args(&["config.yml", "--playback-"])).unwrap_err();
        assert!(matches!(err, ConfigError::Usage));
    }
}
