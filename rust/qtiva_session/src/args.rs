use crate::error::SessionError;
use qtiva_common::LaunchMode;

/// Parsed CLI arguments: config path, launch mode, scripts to play, whether to keep temporary data.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ParsedArgs {
    pub config_path: String,
    pub mode: LaunchMode,
    pub scripts: Vec<String>,
    pub keep_tmp: bool,
}

impl ParsedArgs {
    /// Parse CLI arguments.
    ///
    /// Expected usage:
    /// `qtiva <config.yml> --record[-<profile>] | --playback[-<profile>] [--script <path>]... [--keep-tmp]`
    ///
    /// Order of arguments does not matter. The first non-flag argument is treated
    /// as the config file path.
    pub fn parse(args: &[&str]) -> Result<Self, SessionError> {
        let mut config_path: Option<&str> = None;
        let mut mode: Option<LaunchMode> = None;
        let mut scripts: Vec<String> = Vec::new();
        let mut keep_tmp = false;

        if args.len() == 0 {
            return Err(SessionError::Usage);
        }

        let mut args = args.iter().copied();
        while let Some(arg) = args.next() {
            if arg == "--script" {
                let path = args.next().ok_or(SessionError::Usage)?;
                scripts.push(path.to_string());
                continue;
            }
            if arg == "--keep-tmp" {
                keep_tmp = true;
                continue;
            }

            let parsed_mode = try_parse_mode_arg(arg, "record", LaunchMode::Record)?
                .or(try_parse_mode_arg(arg, "playback", LaunchMode::Playback)?);
            if let Some(new_mode) = parsed_mode {
                if mode.is_some() {
                    return Err(SessionError::ConflictingModes);
                }
                mode = Some(new_mode);
                continue;
            }

            if arg.starts_with("--") {
                return Err(SessionError::UnknownArgument(arg.to_string()));
            }
            if config_path.is_some() {
                return Err(SessionError::UnknownArgument(arg.to_string()));
            }

            config_path = Some(arg);
        }

        let config_path = config_path.ok_or(SessionError::NoConfigPath)?;
        let mode = mode.ok_or(SessionError::NoMode)?;
        if !scripts.is_empty() && matches!(mode, LaunchMode::Record(_)) {
            return Err(SessionError::ScriptsInRecord);
        }

        Ok(Self {
            config_path: config_path.to_string(),
            mode,
            scripts,
            keep_tmp,
        })
    }
}

/// Language of the descriptions in the editor files.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Lang {
    En,
    Ru,
}

impl Lang {
    pub fn from_code(code: &str) -> Option<Self> {
        match code {
            "en" => Some(Self::En),
            "ru" => Some(Self::Ru),
            _ => None,
        }
    }

    /// Takes "ru", "ru-RU" and "ru_RU".
    pub fn from_locale(locale: &str) -> Option<Self> {
        Self::from_code(locale.split(['-', '_']).next()?)
    }
}

/// Parsed CLI arguments of `qtiva <config.yml> --setup-editor [--lang ru|en]`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SetupEditorArgs {
    pub config_path: String,
    pub lang: Option<Lang>,
}

impl SetupEditorArgs {
    const FLAG: &'static str = "--setup-editor";

    pub fn is_requested(args: &[&str]) -> bool {
        args.contains(&Self::FLAG)
    }

    pub fn parse(args: &[&str]) -> Result<Self, SessionError> {
        let mut config_path: Option<&str> = None;
        let mut lang: Option<Lang> = None;

        let mut args = args.iter().copied();
        while let Some(arg) = args.next() {
            if arg == Self::FLAG {
                continue;
            }
            if arg == "--lang" {
                let code = args.next().ok_or(SessionError::Usage)?;
                lang = Some(Lang::from_code(code).ok_or(SessionError::Usage)?);
                continue;
            }
            if arg.starts_with("--") || config_path.is_some() {
                return Err(SessionError::UnknownArgument(arg.to_string()));
            }
            config_path = Some(arg);
        }

        Ok(Self {
            config_path: config_path.ok_or(SessionError::NoConfigPath)?.to_string(),
            lang,
        })
    }
}

/// Parsed CLI arguments of `qtiva <config.yml> --update-ids [--check]`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UpdateIdsArgs {
    pub config_path: String,
    pub check: bool,
}

impl UpdateIdsArgs {
    const FLAG: &'static str = "--update-ids";

    pub fn is_requested(args: &[&str]) -> bool {
        args.contains(&Self::FLAG)
    }

    pub fn parse(args: &[&str]) -> Result<Self, SessionError> {
        let mut config_path: Option<&str> = None;
        let mut check = false;

        for arg in args.iter().copied() {
            if arg == Self::FLAG {
                continue;
            }
            if arg == "--check" {
                check = true;
                continue;
            }
            if arg.starts_with("--") || config_path.is_some() {
                return Err(SessionError::UnknownArgument(arg.to_string()));
            }
            config_path = Some(arg);
        }

        Ok(Self {
            config_path: config_path.ok_or(SessionError::NoConfigPath)?.to_string(),
            check,
        })
    }
}

fn try_parse_mode_arg(
    arg: &str,
    profile: &str,
    make: impl FnOnce(String) -> LaunchMode,
) -> Result<Option<LaunchMode>, SessionError> {
    let Some(rest) = arg.strip_prefix("--").and_then(|s| s.strip_prefix(profile)) else {
        return Ok(None);
    };

    let profile_name = if rest.is_empty() {
        profile.to_string()
    } else if let Some(suffix) = rest.strip_prefix('-') {
        if suffix.is_empty() {
            return Err(SessionError::Usage);
        }
        format!("{profile}-{suffix}")
    } else {
        return Err(SessionError::UnknownArgument(arg.to_string()));
    };

    Ok(Some(make(profile_name)))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ok_args() {
        let parsed = ParsedArgs::parse(&["config.yml", "--record"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Record("record".into()));

        let parsed = ParsedArgs::parse(&["config.yml", "--record-ci"]).unwrap();
        assert_eq!(parsed.mode, LaunchMode::Record("record-ci".into()));

        let parsed = ParsedArgs::parse(&["config.yml", "--playback"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Playback("playback".into()));

        let parsed = ParsedArgs::parse(&["--playback-smoke", "config.yml"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Playback("playback-smoke".into()));

        let parsed = ParsedArgs::parse(&["--record-local", "/path/to/config.yml"]).unwrap();
        assert_eq!(parsed.config_path, "/path/to/config.yml");
        assert_eq!(parsed.mode, LaunchMode::Record("record-local".into()));
        assert!(parsed.scripts.is_empty());
    }

    #[test]
    fn scripts_in_given_order() {
        let parsed = ParsedArgs::parse(&[
            "--script",
            "b.js",
            "config.yml",
            "--playback-slow",
            "--script",
            "a.js",
        ])
        .unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.mode, LaunchMode::Playback("playback-slow".into()));
        assert_eq!(parsed.scripts, vec!["b.js".to_string(), "a.js".to_string()]);

        // The value is taken as is, even if it looks like a flag
        let parsed =
            ParsedArgs::parse(&["config.yml", "--playback", "--script", "--x.js"]).unwrap();
        assert_eq!(parsed.scripts, vec!["--x.js".to_string()]);
    }

    #[test]
    fn err_scripts() {
        let err = ParsedArgs::parse(&["config.yml", "--playback", "--script"]).unwrap_err();
        assert!(matches!(err, SessionError::Usage));

        let err = ParsedArgs::parse(&["config.yml", "--record", "--script", "a.js"]).unwrap_err();
        assert!(matches!(err, SessionError::ScriptsInRecord));
    }

    #[test]
    fn keep_tmp() {
        let parsed = ParsedArgs::parse(&["config.yml", "--record"]).unwrap();
        assert!(!parsed.keep_tmp);

        let parsed = ParsedArgs::parse(&["--keep-tmp", "config.yml", "--playback"]).unwrap();
        assert!(parsed.keep_tmp);
        assert_eq!(parsed.config_path, "config.yml");
    }

    #[test]
    fn lang_from_locale() {
        for locale in ["ru", "ru-RU", "ru_RU"] {
            assert_eq!(Lang::from_locale(locale), Some(Lang::Ru));
        }
        assert_eq!(Lang::from_locale("en-US"), Some(Lang::En));
        for locale in ["", "C", "de-DE"] {
            assert_eq!(Lang::from_locale(locale), None);
        }
    }

    #[test]
    fn setup_editor() {
        assert!(!SetupEditorArgs::is_requested(&["config.yml", "--record"]));
        assert!(SetupEditorArgs::is_requested(&[
            "config.yml",
            "--setup-editor"
        ]));

        let parsed = SetupEditorArgs::parse(&["config.yml", "--setup-editor"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.lang, None);

        let parsed =
            SetupEditorArgs::parse(&["--lang", "ru", "--setup-editor", "config.yml"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert_eq!(parsed.lang, Some(Lang::Ru));

        let err = SetupEditorArgs::parse(&["--setup-editor"]).unwrap_err();
        assert!(matches!(err, SessionError::NoConfigPath));

        for lang in [&["--lang"][..], &["--lang", "de"]] {
            let args = [&["config.yml", "--setup-editor"][..], lang].concat();
            let err = SetupEditorArgs::parse(&args).unwrap_err();
            assert!(matches!(err, SessionError::Usage));
        }

        let err =
            SetupEditorArgs::parse(&["config.yml", "--setup-editor", "--record"]).unwrap_err();
        assert!(matches!(err, SessionError::UnknownArgument(_)));
    }

    #[test]
    fn update_ids() {
        assert!(!UpdateIdsArgs::is_requested(&["config.yml", "--record"]));
        assert!(UpdateIdsArgs::is_requested(&["config.yml", "--update-ids"]));

        let parsed = UpdateIdsArgs::parse(&["config.yml", "--update-ids"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert!(!parsed.check);

        let parsed = UpdateIdsArgs::parse(&["--check", "--update-ids", "config.yml"]).unwrap();
        assert_eq!(parsed.config_path, "config.yml");
        assert!(parsed.check);

        let err = UpdateIdsArgs::parse(&["--update-ids"]).unwrap_err();
        assert!(matches!(err, SessionError::NoConfigPath));

        for other in ["--record", "--playback", "--setup-editor", "--lang"] {
            let err = UpdateIdsArgs::parse(&["config.yml", "--update-ids", other]).unwrap_err();
            assert!(matches!(err, SessionError::UnknownArgument(_)), "{other}");
        }

        let err = ParsedArgs::parse(&["config.yml", "--playback", "--check"]).unwrap_err();
        assert!(matches!(err, SessionError::UnknownArgument(_)));
    }

    #[test]
    fn err_args() {
        let err = ParsedArgs::parse(&["config.yml", "--record", "--playback"]).unwrap_err();
        assert!(matches!(err, SessionError::ConflictingModes));

        let err = ParsedArgs::parse(&["--record"]).unwrap_err();
        assert!(matches!(err, SessionError::NoConfigPath));

        let err = ParsedArgs::parse(&["config.yml"]).unwrap_err();
        assert!(matches!(err, SessionError::NoMode));

        let err = ParsedArgs::parse(&[]).unwrap_err();
        assert!(matches!(err, SessionError::Usage));

        let err = ParsedArgs::parse(&["config.yml", "--record", "--verbose"]).unwrap_err();
        assert!(matches!(err, SessionError::UnknownArgument(_)));

        let err = ParsedArgs::parse(&["config.yml", "--record-"]).unwrap_err();
        assert!(matches!(err, SessionError::Usage));

        let err = ParsedArgs::parse(&["config.yml", "--playback-"]).unwrap_err();
        assert!(matches!(err, SessionError::Usage));
    }
}
