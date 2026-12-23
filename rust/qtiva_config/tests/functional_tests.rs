use std::{
    collections::BTreeMap,
    path::{Path, PathBuf},
    time::Duration,
};

use qtiva_common::Platform;
use qtiva_config::{
    parse_and_validate_config, parse_and_validate_str, ConfigError, ProfileKind, TextIndexBehavior,
    RUN_TMP_DIR, SCRIPT_TMP_DIR,
};

macro_rules! tests_data {
    ($rel:expr) => {{
        std::path::PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("tests")
            .join("data")
            .join($rel)
    }};
}

macro_rules! empty_dotenv {
    () => {
        BTreeMap::new()
    };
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
    let err = parse_and_validate_config(&tests_data!("invalid_profile_fields.yml")).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::InvalidProfileFields { ref platform, ref fields, .. }
            if platform == "android" && fields == "path, working_dir"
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
fn tmp_dirs_stay_for_the_launch() {
    let yaml = r#"
project: test
env: { DATA: "${qtiva:script_tmp_dir}/data" }
apps:
  app1:
    mapping: ./test.yaml
    args: ["--fake-paths", "${qtiva:run_tmp_dir}", "${DATA}"]
    profiles:
      linux:
        path: /usr/bin/app
        working_dir: ${qtiva:run_tmp_dir}
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let ProfileKind::Desktop(desktop) = &config.apps["app1"].profiles()["linux"].kind else {
        panic!("not a desktop profile");
    };
    let script_data = format!("{SCRIPT_TMP_DIR}/data");
    assert_eq!(
        desktop.args,
        ["--fake-paths", RUN_TMP_DIR, script_data.as_str()]
    );
    assert_eq!(desktop.env["DATA"], script_data);
    assert_eq!(desktop.working_dir, Some(PathBuf::from(RUN_TMP_DIR)));
}

#[test]
fn unknown_qtiva_var_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    args: ["${qtiva:tmp_dir}"]
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::UnknownQtivaVar(name) if name == "${qtiva:tmp_dir}"),
        "got: {err:?}"
    );
}

#[test]
fn tmp_dirs_not_allowed_outside_desktop_launch() {
    let in_mapping = r#"
project: test
apps:
  app1:
    mapping: ${qtiva:run_tmp_dir}/test.yaml
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let in_android = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: /qt/lib
        intent_extras:
          es_data: ${qtiva:script_tmp_dir}
"#;
    for yaml in [in_mapping, in_android] {
        let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
        assert!(
            matches!(&err, ConfigError::QtivaVarNotAllowed(_)),
            "got: {err:?}"
        );
    }
}

// ==========================================================================
// Valid config - minimal / edge cases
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
    assert!(config.record_profiles.is_empty());
    assert!(config.playback_profiles.is_empty());
}

#[test]
fn valid_config_with_env_substitution() {
    let yaml = r#"
project: test
env:
  MY_VAR: app_value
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
    let linux = config
        .apps
        .get("app1")
        .unwrap()
        .profiles()
        .get("linux")
        .unwrap();
    if let ProfileKind::Desktop(ref d) = linux.kind {
        assert_eq!(d.path, PathBuf::from("app_value/bin"));
    } else {
        panic!("expected Desktop");
    }
}

#[test]
fn dotenv_provides_variables() {
    let config = parse_and_validate_config(&tests_data!("dotenv_dir/dotenv_config.yml")).unwrap();
    let profile = &config
        .apps
        .get("app1")
        .unwrap()
        .profiles()
        .get("linux")
        .unwrap()
        .kind;
    match profile {
        ProfileKind::Desktop(desktop) => {
            assert_eq!(desktop.path, PathBuf::from("/from/dotenv/builds/linux/app"));
        }
        _ => unreachable!(),
    }
}

// ==========================================================================
// Record section
// ==========================================================================

#[test]
fn record_only_with_defaults() {
    let config = parse_and_validate_config(&tests_data!("record_only.yml")).unwrap();
    assert_eq!(config.record_profiles.len(), 1);
    let record = config.record_profiles.get("record").unwrap();
    assert_eq!(record.output_dir, PathBuf::from("./scripts"));
    assert_eq!(record.indent_width, 4); // default
    assert_eq!(record.text_index_behavior, TextIndexBehavior::OnlyIndex);
}

#[test]
fn record_playback_full() {
    let config = parse_and_validate_config(&tests_data!("record_playback.yml")).unwrap();

    // Record: default + ci + local
    assert_eq!(config.record_profiles.len(), 3);
    let record = config.record_profiles.get("record").unwrap();
    assert_eq!(record.output_dir, PathBuf::from("./scripts"));
    assert_eq!(record.indent_width, 4);

    let ci = config.record_profiles.get("record-ci").unwrap();
    assert_eq!(ci.output_dir, PathBuf::from("./artifacts/scripts"));
    assert_eq!(ci.indent_width, 2);

    let local = config.record_profiles.get("record-local").unwrap();
    assert_eq!(local.output_dir, PathBuf::from("./scripts")); // inherited

    // Playback: default + smoke + ci
    assert_eq!(config.playback_profiles.len(), 3);
    let playback = config.playback_profiles.get("playback").unwrap();
    assert_eq!(playback.timeout, Duration::from_millis(5000));
    assert_eq!(playback.scripts.len(), 2);

    let smoke = config.playback_profiles.get("playback-smoke").unwrap();
    assert_eq!(smoke.timeout, Duration::from_millis(1500));
    assert_eq!(smoke.scripts.len(), 1);

    let pci = config.playback_profiles.get("playback-ci").unwrap();
    assert_eq!(pci.timeout, Duration::from_millis(15000));
    assert!(pci.show_app_log);
    assert_eq!(pci.scripts.len(), 2); // inherited from default
}

#[test]
fn record_no_default_profile_when_output_dir_missing() {
    let config = parse_and_validate_config(&tests_data!("record_no_default.yml")).unwrap();
    // No implicit "record" profile because output_dir not set at top level
    assert!(!config.record_profiles.contains_key("record"));
    // But record-ci should exist because it has output_dir
    assert_eq!(config.record_profiles.len(), 1);
    let ci = config.record_profiles.get("record-ci").unwrap();
    assert_eq!(ci.output_dir, PathBuf::from("./ci_scripts"));
    assert_eq!(ci.indent_width, 2); // inherited from section defaults
}

#[test]
fn bad_record_profile_name_returns_error() {
    let err = parse_and_validate_config(&tests_data!("bad_record_profile_name.yml")).unwrap_err();
    assert!(
        matches!(&err, ConfigError::InvalidSectionProfileName { .. }),
        "got: {err:?}"
    );
}

#[test]
fn record_copy_of() {
    let config = parse_and_validate_config(&tests_data!("record_copy_of.yml")).unwrap();
    let derived = config.record_profiles.get("record-derived").unwrap();
    // Inherited from record-base
    assert_eq!(derived.output_dir, PathBuf::from("./base_scripts"));
    assert_eq!(derived.indent_width, 2);
}

#[test]
fn record_circular_copy_of_returns_error() {
    let err = parse_and_validate_config(&tests_data!("record_circular_copy_of.yml")).unwrap_err();
    assert!(
        matches!(&err, ConfigError::SectionCopyOfCircularChain { .. }),
        "got: {err:?}"
    );
}

// ==========================================================================
// Playback section
// ==========================================================================

#[test]
fn playback_timeout_formats() {
    let config = parse_and_validate_config(&tests_data!("playback_timeouts.yml")).unwrap();

    let default = config.playback_profiles.get("playback").unwrap();
    assert_eq!(default.timeout, Duration::from_millis(90_000)); // 1m30s

    let fast = config.playback_profiles.get("playback-fast").unwrap();
    assert_eq!(fast.timeout, Duration::from_millis(500));

    let slow = config.playback_profiles.get("playback-slow").unwrap();
    assert_eq!(slow.timeout, Duration::from_millis(120_000)); // 2m
}

#[test]
fn playback_copy_of() {
    let config = parse_and_validate_config(&tests_data!("playback_copy_of.yml")).unwrap();
    let derived = config.playback_profiles.get("playback-derived").unwrap();
    // Own override
    assert_eq!(derived.timeout, Duration::from_millis(20_000));
    // Inherited from playback-base
    assert!(derived.show_app_log);
    assert_eq!(derived.step_delay, Duration::from_secs(1));
    assert_eq!(derived.scripts, vec![PathBuf::from("./scripts/base.js")]);
    // No pause by default
    let default = config.playback_profiles.get("playback").unwrap();
    assert_eq!(default.step_delay, Duration::ZERO);
}

#[test]
fn no_record_or_playback_section_is_ok() {
    let yaml = r#"
project: simple
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert!(config.record_profiles.is_empty());
    assert!(config.playback_profiles.is_empty());
}

#[test]
fn playback_no_scripts_means_no_profile() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  timeout: 5s
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    // No scripts at top level -> no implicit "playback" profile
    assert!(config.playback_profiles.is_empty());
}

// ==========================================================================
// Playback target_platform
// ==========================================================================

#[test]
fn playback_target_platform_at_section_level() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  target_platform: linux
  scripts:
    - ./test.js
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let playback = config.playback_profiles.get("playback").unwrap();
    assert_eq!(playback.target_platform, Some(Platform::Linux));
}

#[test]
fn playback_target_platform_none_by_default() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  scripts:
    - ./test.js
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let playback = config.playback_profiles.get("playback").unwrap();
    assert_eq!(playback.target_platform, None);
}

#[test]
fn playback_target_platform_profile_overrides_section() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  target_platform: linux
  scripts:
    - ./test.js
  profiles:
    playback-android:
      target_platform: android
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let default = config.playback_profiles.get("playback").unwrap();
    assert_eq!(default.target_platform, Some(Platform::Linux));
    let android = config.playback_profiles.get("playback-android").unwrap();
    assert_eq!(android.target_platform, Some(Platform::Android));
}

#[test]
fn playback_target_platform_inherited_from_section_when_absent_in_profile() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  target_platform: macos
  scripts:
    - ./test.js
  profiles:
    playback-ci:
      timeout: 10s
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let ci = config.playback_profiles.get("playback-ci").unwrap();
    assert_eq!(ci.target_platform, Some(Platform::MacOS));
}

#[test]
fn playback_target_platform_copy_of_inherits() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  scripts:
    - ./test.js
  profiles:
    playback-base:
      target_platform: windows
    playback-derived:
      copy_of: playback-base
      timeout: 20s
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let derived = config.playback_profiles.get("playback-derived").unwrap();
    assert_eq!(derived.target_platform, Some(Platform::Windows));
}

#[test]
fn playback_target_platform_copy_of_child_overrides_parent() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  scripts:
    - ./test.js
  profiles:
    playback-base:
      target_platform: windows
    playback-derived:
      copy_of: playback-base
      target_platform: android
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let derived = config.playback_profiles.get("playback-derived").unwrap();
    assert_eq!(derived.target_platform, Some(Platform::Android));
}

#[test]
fn playback_invalid_target_platform_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  target_platform: freebsd
  scripts:
    - ./test.js
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(&err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn playback_invalid_target_platform_in_profile_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  scripts:
    - ./test.js
  profiles:
    playback-bad:
      target_platform: solaris
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(&err, ConfigError::Yaml(_)), "got: {err:?}");
}

// ==========================================================================
// deny_unknown_fields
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
fn unknown_field_in_record_section_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
record:
  output_dir: ./scripts
  unknown_field: oops
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn unknown_field_in_playback_profile_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  scripts:
    - ./test.js
  profiles:
    playback-ci:
      unknown_field: oops
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn invalid_text_index_behavior_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
record:
  output_dir: ./scripts
  text_index_behavior: bad_value
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(&err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn variable_in_script_template_returns_yaml_error() {
    let yaml = r#"
project: test
env:
  USER_NAME: tester
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
record:
  output_dir: ./scripts
  script_template: "${USER_NAME}_{index}.js"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(&err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn folder_in_script_template_returns_yaml_error() {
    let config = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
record:
  output_dir: ./scripts
"#;
    for template in ["sub/{index}.js", r"sub\{index}.js"] {
        for record in [
            format!("  script_template: '{template}'"),
            format!("  profiles: {{ record-ci: {{ script_template: '{template}' }} }}"),
        ] {
            let yaml = format!("{config}{record}");
            let err = parse_and_validate_str(&yaml, &empty_dotenv!()).unwrap_err();
            assert!(
                matches!(&err, ConfigError::Yaml(_)) && err.to_string().contains("output_dir"),
                "{record}: {err:?}"
            );
        }
    }
}

#[test]
fn invalid_timeout_format_returns_yaml_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  timeout: "5000"
  scripts:
    - ./test.js
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(matches!(&err, ConfigError::Yaml(_)), "got: {err:?}");
}

#[test]
fn timeout_is_at_least_one_millisecond() {
    let config = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
playback:
  step_delay: 0s
  scripts: [./test.js]
"#;
    for (timeout, valid) in [("0s", false), ("500us", false), ("1ms", true)] {
        for playback in [
            format!("  timeout: {timeout}"),
            format!("  profiles: {{ playback-ci: {{ timeout: {timeout} }} }}"),
        ] {
            let result = parse_and_validate_str(&format!("{config}{playback}"), &empty_dotenv!());
            match result {
                Ok(_) => assert!(valid, "{playback}"),
                Err(err) => assert!(
                    !valid && err.to_string().contains("timeout must be >= 1ms"),
                    "{playback}: {err:?}"
                ),
            }
        }
    }
}

// ==========================================================================
// Reserved QTIVA_* env keys
// ==========================================================================

#[test]
fn reserved_env_key_in_global_env() {
    let yaml = r#"
project: test
env:
  QTIVA_SOMETHING: "bad"
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::ReservedEnvKey { ref key, .. } if key == "QTIVA_SOMETHING"),
        "got: {err:?}"
    );
}

#[test]
fn reserved_env_key_in_app_env() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    env:
      QTIVA_MODE: "bad"
    profiles:
      linux:
        path: /bin/app
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::ReservedEnvKey { ref key, .. } if key == "QTIVA_MODE"),
        "got: {err:?}"
    );
}

#[test]
fn reserved_env_key_in_profile_env() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
        env:
          QTIVA_APP_ID: "bad"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::ReservedEnvKey { ref key, .. } if key == "QTIVA_APP_ID"),
        "got: {err:?}"
    );
}

#[test]
fn non_reserved_env_key_is_ok() {
    let yaml = r#"
project: test
env:
  MY_QTIVA_SETTING: "ok"
  QT_SCALE_FACTOR: "2"
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert_eq!(config.apps.len(), 1);
}

// ==========================================================================
// Intent extras
// ==========================================================================

#[test]
fn valid_intent_extras() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          es_server: "example.com"
          ez_debug: true
          ei_count: 42
          el_timestamp: 1234567890123
          ef_ratio: 3.14
          eu_callback: "content://my.provider"
          esa_tags: ["a", "b", "c"]
          eia_ids: [1, 2, 3]
          ela_big: [100, 200, 300]
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let app = config.apps.get("app1").unwrap();
    let profile = app.profiles().get("android").unwrap();
    if let ProfileKind::Android(ref a) = profile.kind {
        assert_eq!(a.intent_extras.len(), 9);
    } else {
        panic!("expected Android");
    }
}

#[test]
fn intent_extras_invalid_prefix() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          xx_bad: "value"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::InvalidIntentExtraKey { ref key, .. } if key == "xx_bad"),
        "got: {err:?}"
    );
}

#[test]
fn intent_extras_empty_name() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          es_: "value"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::InvalidIntentExtraKey { ref key, .. } if key == "es_"),
        "got: {err:?}"
    );
}

#[test]
fn intent_extras_type_mismatch_string_got_int() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          es_name: 42
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::IntentExtraTypeMismatch { ref key, .. } if key == "es_name"),
        "got: {err:?}"
    );
}

#[test]
fn intent_extras_type_mismatch_bool_got_string() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          ez_flag: "true"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::IntentExtraTypeMismatch { ref key, .. } if key == "ez_flag"),
        "got: {err:?}"
    );
}

#[test]
fn intent_extras_reserved_qtiva_name() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          es_QTIVA_MODE: "record"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::ReservedIntentExtraName { ref name, .. } if name == "QTIVA_MODE"),
        "got: {err:?}"
    );
}

#[test]
fn intent_extras_on_desktop_profile_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      linux:
        path: /bin/app
        intent_extras:
          es_key: "value"
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::InvalidProfileFields { ref platform, ref fields, .. }
            if platform == "desktop" && fields.contains("intent_extras")
        ),
        "got: {err:?}"
    );
}

#[test]
fn intent_extras_with_env_substitution() {
    let yaml = r#"
project: test
env:
  MY_SERVER: "prod.example.com"
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          es_SERVER: "${MY_SERVER}"
          esa_hosts: ["${MY_SERVER}", "backup.example.com"]
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let app = config.apps.get("app1").unwrap();
    let profile = app.profiles().get("android").unwrap();
    if let ProfileKind::Android(ref a) = profile.kind {
        assert_eq!(a.intent_extras.len(), 2);
        let server = a
            .intent_extras
            .iter()
            .find(|e| e.name() == "SERVER")
            .unwrap();
        assert_eq!(server.am_flag(), "--es");
        assert_eq!(server.am_value(), "prod.example.com");
        let hosts = a
            .intent_extras
            .iter()
            .find(|e| e.name() == "hosts")
            .unwrap();
        assert_eq!(hosts.am_flag(), "--esa");
        assert_eq!(hosts.am_value(), "prod.example.com,backup.example.com");
    } else {
        panic!("expected Android");
    }
}

#[test]
fn intent_extras_int_out_of_i32_range() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ./qt/lib
        intent_extras:
          ei_big: 3000000000
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(&err, ConfigError::IntentExtraTypeMismatch { ref key, .. } if key == "ei_big"),
        "got: {err:?}"
    );
}

// ==========================================================================
// qt_libs and unsafe_pack_libs_fallback
// ==========================================================================

#[test]
fn missing_android_qt_libs_returns_error() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      android:
        apk: ./app.apk
"#;
    let err = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap_err();
    assert!(
        matches!(
            &err,
            ConfigError::MissingProfileField { field, .. } if *field == "qt_libs"
        ),
        "got: {err:?}"
    );
}

#[test]
fn unsafe_pack_libs_fallback_default_false() {
    let yaml = r#"
project: test
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert!(!config.unsafe_pack_libs_fallback);
}

#[test]
fn unsafe_pack_libs_fallback_parsed() {
    let yaml = r#"
project: test
unsafe_pack_libs_fallback: true
apps:
  app1:
    mapping: ./test.yaml
    profiles:
      linux:
        path: /usr/bin/app
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    assert!(config.unsafe_pack_libs_fallback);
}

#[test]
fn android_qt_libs_resolved() {
    let yaml = r#"
project: test
env:
  QT_DIR: /opt/qt/6.8.3
apps:
  app1:
    mapping: ./m.yaml
    profiles:
      android:
        apk: ./app.apk
        qt_libs: ${QT_DIR}/android_arm64_v8a/lib
"#;
    let config = parse_and_validate_str(yaml, &empty_dotenv!()).unwrap();
    let profile = config
        .apps
        .get("app1")
        .unwrap()
        .profiles()
        .get("android")
        .unwrap();
    if let ProfileKind::Android(ref a) = profile.kind {
        assert_eq!(
            a.qt_libs,
            PathBuf::from("/opt/qt/6.8.3/android_arm64_v8a/lib")
        );
    } else {
        panic!("expected Android");
    }
}
