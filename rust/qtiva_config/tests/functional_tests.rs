use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use qtiva_config::{
    parse_and_validate_config, parse_and_validate_str, AndroidProfile, ConfigError,
    DesktopProfile, Platform, ProfileKind, ValidatedApp, ValidatedConfig, ValidatedProfile,
};
use qtiva_tests::tests_data;

macro_rules! empty_dotenv {
    () => {{
        BTreeMap::new()
    }};
}

// ==========================================================================
// API basics
// ==========================================================================

#[test]
fn empty_path_returns_empty_path_error() {
    let err = parse_and_validate_config(Path::new("")).unwrap_err();
    assert!(matches!(err, ConfigError::EmptyPath));
}

#[test]
fn nonexistent_file_returns_io_error() {
    let err = parse_and_validate_config(Path::new("/nonexistent/path.yml")).unwrap_err();
    assert!(matches!(err, ConfigError::Io(_)));
}

#[test]
fn bad_yaml_returns_yaml_error() {
    let err = parse_and_validate_config(&tests_data!("bad_syntax.yml")).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)));
}

#[test]
fn unknown_field_returns_yaml_error() {
    let err = parse_and_validate_config(&tests_data!("unknown_field.yml")).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)), "got: {err:?}");
}

// ==========================================================================
// Validation errors
// ==========================================================================

#[test]
fn missing_project_field() {
    let err = parse_and_validate_config(&tests_data!("missing_project.yml")).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)));
}

#[test]
fn empty_project_field() {
    let yaml = "project: '  '\napps:\n  a:\n    mapping: ./m.yaml\n    profiles:\n      linux:\n        path: /bin/a\n";
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::MissingField(f) if f == "project"),
        "got: {err:?}"
    );
}

#[test]
fn empty_apps_returns_missing_field() {
    let err = parse_and_validate_config(&tests_data!("empty_apps.yml")).unwrap_err();
    assert!(
        matches!(&err, ConfigError::MissingField(f) if f == "apps"),
        "got: {err:?}"
    );
}

#[test]
fn bad_copy_of_returns_not_found() {
    let err = parse_and_validate_config(&tests_data!("bad_copy_of.yml")).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::CopyOfNotFound { parent_id, .. } if parent_id == "nonexistent_parent"
        ),
        "got: {err:?}"
    );
}

#[test]
fn circular_copy_of_returns_chain_error() {
    let err = parse_and_validate_config(&tests_data!("circular_copy_of.yml")).unwrap_err();
    assert!(
        matches!(&err, ConfigError::CopyOfCircularChain { .. }),
        "got: {err:?}"
    );
}

#[test]
fn missing_desktop_path_returns_profile_field_error() {
    let err = parse_and_validate_config(&tests_data!("missing_path.yml")).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::MissingProfileField { field, .. } if *field == "path"
        ),
        "got: {err:?}"
    );
}

#[test]
fn missing_mapping_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::MissingAppField { field, .. } if *field == "mapping"),
        "got: {err:?}"
    );
}

#[test]
fn no_profiles_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles: {}
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(err, ConfigError::NoProfiles(_)), "got: {err:?}");
}

#[test]
fn missing_profiles_key_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::MissingAppField { field, .. } if *field == "profiles"),
        "got: {err:?}"
    );
}

#[test]
fn missing_android_apk_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      android:
        architecture: arm64-v8a
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::MissingProfileField { field, .. } if *field == "apk"
        ),
        "got: {err:?}"
    );
}

#[test]
fn unknown_platform_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      freebsd:
        path: /usr/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::UnknownProfilePlatform { ref profile, .. } if profile == "freebsd"
        ),
        "got: {err:?}"
    );
}

#[test]
fn empty_profile_suffix_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux-:
        path: /usr/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::EmptyProfileSuffix { .. }),
        "got: {err:?}"
    );
}

#[test]
fn invalid_profile_fields_returns_error() {
    let err =
        parse_and_validate_config(&tests_data!("invalid_profile_fields.yml")).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::InvalidProfileFields { ref platform, ref fields, .. }
            if platform == "android" && fields.contains("working_dir")
        ),
        "got: {err:?}"
    );
}

#[test]
fn desktop_with_android_fields_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /usr/bin/app
        apk: ./wrong.apk
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::InvalidProfileFields { ref platform, ref fields, .. }
            if platform == "desktop" && fields.contains("apk")
        ),
        "got: {err:?}"
    );
}

#[test]
fn unresolved_var_in_profile_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: ${NOWHERE}/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::UnresolvedVar { ref var_name, .. } if var_name == "NOWHERE"
        ),
        "got: {err:?}"
    );
}

#[test]
fn unclosed_var_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: ${UNCLOSED
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::UnclosedVar(ref name) if name == "UNCLOSED"),
        "got: {err:?}"
    );
}

#[test]
fn empty_var_reference_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: ${}/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(err, ConfigError::EmptyVar), "got: {err:?}");
}

// ==========================================================================
// Valid config - full structural comparison
// ==========================================================================

#[test]
fn valid_config_full_structure() {
    let config = parse_and_validate_config(&tests_data!("valid_config.yml")).unwrap();

    let expected = ValidatedConfig {
        project_name: "my_app_tests".into(),
        apps: vec![
            ValidatedApp {
                id: "helper_app".into(),
                mapping: PathBuf::from("./mappings/helper.yaml"),
                profiles: BTreeMap::from([(
                    "linux".into(),
                    ValidatedProfile {
                        platform: Platform::Linux,
                        kind: ProfileKind::Desktop(DesktopProfile {
                            path: PathBuf::from(
                                "/home/user/builds/release/linux/helper",
                            ),
                            working_dir: None,
                            args: vec![],
                            env: BTreeMap::from([
                                ("APP_BUILD".into(), "/home/user/builds/release".into()),
                                ("QT_DIR".into(), "/opt/qt/6.8.3".into()),
                            ]),
                        }),
                        qt_libs: None,
                    },
                )]),
            },
            ValidatedApp {
                id: "main_app".into(),
                mapping: PathBuf::from("./mappings/main_app.yaml"),
                profiles: BTreeMap::from([
                    (
                        "android".into(),
                        ValidatedProfile {
                            platform: Platform::Android,
                            kind: ProfileKind::Android(AndroidProfile {
                                apk: PathBuf::from("./apks/my_app-release.apk"),
                                architecture: "arm64-v8a".into(),
                                device: String::new(),
                            }),
                            qt_libs: Some(PathBuf::from(
                                "/opt/qt/6.8.3/android_arm64_v8a/lib",
                            )),
                        },
                    ),
                    (
                        "linux".into(),
                        ValidatedProfile {
                            platform: Platform::Linux,
                            kind: ProfileKind::Desktop(DesktopProfile {
                                path: PathBuf::from(
                                    "/home/user/builds/release/linux/my_app",
                                ),
                                working_dir: Some(PathBuf::from(
                                    "/home/user/builds/release/linux",
                                )),
                                args: vec![
                                    "--no-splash".into(),
                                    "--lang=en".into(),
                                ],
                                env: BTreeMap::from([
                                    ("APP_BUILD".into(), "/home/user/builds/release".into()),
                                    ("QT_DIR".into(), "/opt/qt/6.8.3".into()),
                                    ("QT_SCALE_FACTOR".into(), "2".into()),
                                ]),
                            }),
                            qt_libs: None,
                        },
                    ),
                    (
                        "macos".into(),
                        ValidatedProfile {
                            platform: Platform::MacOS,
                            kind: ProfileKind::Desktop(DesktopProfile {
                                path: PathBuf::from(
                                    "/Applications/MyApp.app/Contents/MacOS/my_app",
                                ),
                                working_dir: None,
                                args: vec!["--test-mode".into()],
                                env: BTreeMap::from([
                                    ("APP_BUILD".into(), "/home/user/builds/release".into()),
                                    ("MY_ENV_VALUE".into(), "kkkk".into()),
                                    ("QT_DIR".into(), "/opt/qt/6.8.3".into()),
                                    ("QT_SCALE_FACTOR".into(), "2".into()),
                                ]),
                            }),
                            qt_libs: None,
                        },
                    ),
                ]),
            },
        ],
    };

    assert_eq!(config, expected);
}

// ==========================================================================
// copy_of - structural checks
// ==========================================================================

#[test]
fn copy_of_full_structure() {
    let config = parse_and_validate_config(&tests_data!("copy_of_config.yml")).unwrap();

    let derived = config
        .apps
        .iter()
        .find(|a| a.id == "derived_app")
        .expect("derived_app not found");

    // Mapping inherited from base_app
    assert_eq!(derived.mapping, PathBuf::from("./mappings/base.yaml"));

    // linux profile: path inherited, working_dir overridden
    let linux = derived
        .profiles
        .get("linux")
        .expect("linux profile not found");
    assert_eq!(linux.platform, Platform::Linux);
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.path, PathBuf::from("/builds/linux/app"));
        assert_eq!(d.working_dir, Some(PathBuf::from("/tmp/test")));
        // Args overridden at app level: ["--lang=ru"]
        assert_eq!(d.args, vec!["--lang=ru".to_string()]);
    } else {
        panic!("expected Desktop profile for linux");
    }

    // macos profile: inherited from base as-is
    let macos = derived
        .profiles
        .get("macos")
        .expect("macos profile not found");
    assert_eq!(macos.platform, Platform::MacOS);
    if let ProfileKind::Desktop(ref d) = macos.kind {
        assert_eq!(
            d.path,
            PathBuf::from("/Applications/App.app/Contents/MacOS/app")
        );
        assert_eq!(d.working_dir, None);
        // Args inherited from derived_app level: ["--lang=ru"]
        assert_eq!(d.args, vec!["--lang=ru".to_string()]);
    } else {
        panic!("expected Desktop profile for macos");
    }

    // macos-debug: new profile from derived_app
    let macos_debug = derived
        .profiles
        .get("macos-debug")
        .expect("macos-debug profile not found");
    assert_eq!(macos_debug.platform, Platform::MacOS);
    if let ProfileKind::Desktop(ref d) = macos_debug.kind {
        assert_eq!(d.path, PathBuf::from("/builds/macos/app_debug"));
        assert_eq!(d.working_dir, None);
        assert_eq!(d.args, vec!["--lang=ru".to_string()]);
    } else {
        panic!("expected Desktop profile for macos-debug");
    }

    // base_app should also exist and be unchanged
    let base = config
        .apps
        .iter()
        .find(|a| a.id == "base_app")
        .expect("base_app not found");
    assert_eq!(base.profiles.len(), 2);
}

#[test]
fn copy_of_env_merge() {
    let yaml = r#"
project: env_merge
apps:
  base:
    mapping: ./m.yaml
    env:
      A: "from_base"
      B: "from_base"
    profiles:
      linux:
        path: /bin/app

  child:
    copy_of: base
    env:
      B: "from_child"
      C: "from_child"
    profiles:
      linux:
        path: /bin/app2
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let child = config
        .apps
        .iter()
        .find(|a| a.id == "child")
        .expect("child not found");

    let linux = child.profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        // A from base, B overridden by child, C from child
        assert_eq!(d.env.get("A").map(String::as_str), Some("from_base"));
        assert_eq!(d.env.get("B").map(String::as_str), Some("from_child"));
        assert_eq!(d.env.get("C").map(String::as_str), Some("from_child"));
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn copy_of_profile_env_merge() {
    let yaml = r#"
project: profile_env_merge
apps:
  base:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
        env:
          X: "from_base_profile"
          Y: "from_base_profile"

  child:
    copy_of: base
    profiles:
      linux:
        env:
          Y: "from_child_profile"
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let child = config.apps.iter().find(|a| a.id == "child").unwrap();
    let linux = child.profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.env.get("X").map(String::as_str), Some("from_base_profile"));
        assert_eq!(d.env.get("Y").map(String::as_str), Some("from_child_profile"));
    } else {
        panic!("expected Desktop");
    }
}

// ==========================================================================
// Env substitution
// ==========================================================================

#[test]
fn env_self_referencing_chain() {
    let yaml = r#"
project: env_test
env:
  BASE: /opt
  FULL: ${BASE}/app
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: ${FULL}/bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.path, PathBuf::from("/opt/app/bin/app"));
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn profile_env_overrides_app_env() {
    let yaml = r#"
project: env_override
env:
  DIR: /global
apps:
  app1:
    mapping: ./test.yaml
    env:
      DIR: /app_level
    profiles:
      linux:
        path: ${DIR}/bin/app
        env:
          DIR: /profile_level
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.env.get("DIR").map(String::as_str), Some("/profile_level"));
        // path is resolved with profile_env where DIR=/profile_level
        assert_eq!(d.path, PathBuf::from("/profile_level/bin/app"));
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn app_env_overrides_global_env() {
    let yaml = r#"
project: env_test
env:
  MY_VAR: global_value
apps:
  app1:
    mapping: ./test.yaml
    env:
      MY_VAR: app_value
    profiles:
      linux:
        path: ${MY_VAR}/bin
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.path, PathBuf::from("app_value/bin"));
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn dotenv_provides_variables() {
    let config = parse_and_validate_config(&tests_data!("dotenv_dir/dotenv_config.yml")).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    assert_eq!(
        linux.qt_libs,
        Some(PathBuf::from("/from/dotenv/qt/lib"))
    );
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.path, PathBuf::from("/from/dotenv/builds/linux/app"));
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn config_env_overrides_dotenv() {
    let yaml = r#"
project: test
env:
  DOTENV_BUILD: /overridden
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: ${DOTENV_BUILD}/app
"#;
    // Simulate dotenv providing DOTENV_BUILD
    let mut dotenv = BTreeMap::new();
    dotenv.insert("DOTENV_BUILD".into(), "/from/dotenv".into());
    let config = parse_and_validate_str(yaml, &dotenv).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        // Config env should win over dotenv
        assert_eq!(d.path, PathBuf::from("/overridden/app"));
    } else {
        panic!("expected Desktop");
    }
}

// ==========================================================================
// Minimal / edge-case configs via parse_and_validate_str
// ==========================================================================

#[test]
fn minimal_config() {
    let yaml = r#"
project: minimal
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert_eq!(config.project_name, "minimal");
    assert_eq!(config.apps.len(), 1);
    assert_eq!(config.apps[0].profiles.len(), 1);
    let linux = config.apps[0].profiles.get("linux").unwrap();
    assert_eq!(linux.platform, Platform::Linux);
    assert_eq!(linux.qt_libs, None);
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.working_dir, None);
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn android_profile_detection() {
    let yaml = r#"
project: android_test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      android:
        apk: ./app.apk
        architecture: arm64-v8a
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let android = config.apps[0].profiles.get("android").unwrap();
    assert_eq!(android.platform, Platform::Android);
    assert!(matches!(android.kind, ProfileKind::Android(_)));
    if let ProfileKind::Android(ref a) = android.kind {
        assert_eq!(a.apk, PathBuf::from("./app.apk"));
        assert_eq!(a.architecture, "arm64-v8a");
        assert_eq!(a.device, "");
    }
}

#[test]
fn android_minimal_only_apk() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      android:
        apk: ./app.apk
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let android = config.apps[0].profiles.get("android").unwrap();
    if let ProfileKind::Android(ref a) = android.kind {
        assert_eq!(a.apk, PathBuf::from("./app.apk"));
        assert_eq!(a.architecture, "");
        assert_eq!(a.device, "");
    } else {
        panic!("expected Android");
    }
}

#[test]
fn profile_with_suffix() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux-debug:
        path: /debug/app
      linux-release:
        path: /release/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert_eq!(config.apps[0].profiles.len(), 2);
    let debug = config.apps[0].profiles.get("linux-debug").unwrap();
    let release = config.apps[0].profiles.get("linux-release").unwrap();
    assert_eq!(debug.platform, Platform::Linux);
    assert_eq!(release.platform, Platform::Linux);
}

#[test]
fn profile_args_override_app_args() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    args: ["--app-arg"]
    profiles:
      linux:
        path: /bin/app
        args: ["--profile-arg"]
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.args, vec!["--profile-arg".to_string()]);
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn profile_inherits_app_args_when_empty() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    args: ["--app-arg"]
    profiles:
      linux:
        path: /bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.args, vec!["--app-arg".to_string()]);
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn qt_libs_resolved_for_desktop() {
    let yaml = r#"
project: test
env:
  QT: /opt/qt
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /bin/app
        qt_libs: ${QT}/lib
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    assert_eq!(linux.qt_libs, Some(PathBuf::from("/opt/qt/lib")));
}

#[test]
fn multiple_apps_ordering() {
    let yaml = r#"
project: test
apps:
  z_app:
    mapping: ./z.yaml
    profiles:
      linux:
        path: /bin/z
  a_app:
    mapping: ./a.yaml
    profiles:
      linux:
        path: /bin/a
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    // BTreeMap iterates in sorted order, so a_app comes first
    assert_eq!(config.apps.len(), 2);
    assert_eq!(config.apps[0].id, "a_app");
    assert_eq!(config.apps[1].id, "z_app");
}

#[test]
fn env_substitution_in_mapping() {
    let yaml = r#"
project: test
env:
  DIR: /my/mappings
apps:
  app1:
    mapping: ${DIR}/app.yaml
    profiles:
      linux:
        path: /bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert_eq!(config.apps[0].mapping, PathBuf::from("/my/mappings/app.yaml"));
}

#[test]
fn env_substitution_in_args() {
    let yaml = r#"
project: test
env:
  LANG: en
apps:
  app1:
    mapping: ./m.yaml
    args: ["--lang=${LANG}"]
    profiles:
      linux:
        path: /bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let linux = config.apps[0].profiles.get("linux").unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.args, vec!["--lang=en".to_string()]);
    } else {
        panic!("expected Desktop");
    }
}

// ==========================================================================
// deny_unknown_fields - various levels
// ==========================================================================

#[test]
fn unknown_field_in_profile_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /usr/bin/app
        unknown_stuff: oops
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn unknown_field_in_top_level_returns_yaml_error() {
    let yaml = r#"
project: test
extra_field: oops
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)), "got: {err:?}");
}
