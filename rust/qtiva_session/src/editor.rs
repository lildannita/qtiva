use std::{
    collections::BTreeSet,
    fs,
    path::{Component, Path, PathBuf},
};

use crate::{
    args::{Lang, SetupEditorArgs, UpdateIdsArgs},
    error::SessionError,
    utils::ensure_dir,
};

const EDITOR_DIR: &str = ".qtiva";
const JSCONFIG: &str = include_str!("editor/jsconfig.json");
const CONFIG_SCHEMA: &str = "qtiva.schema.json";
const MAPPING_SCHEMA: &str = "mapping.schema.json";
const SCHEMA_COMMENT: &str = "# yaml-language-server: $schema=";

pub struct EditorSetup {
    passed: bool,
    report: String,
}

impl EditorSetup {
    pub fn is_requested(args: &[&str]) -> bool {
        SetupEditorArgs::is_requested(args) || UpdateIdsArgs::is_requested(args)
    }

    /// `system_locale` chooses the language of the first setup without `--lang`.
    pub fn run(args: &[&str], system_locale: &str) -> Result<Self, SessionError> {
        if SetupEditorArgs::is_requested(args) {
            Self::set_up(SetupEditorArgs::parse(args)?, system_locale)
        } else if UpdateIdsArgs::is_requested(args) {
            Self::update_ids(UpdateIdsArgs::parse(args)?)
        } else {
            unreachable!("is_requested() is checked before run()");
        }
    }

    fn set_up(args: SetupEditorArgs, system_locale: &str) -> Result<Self, SessionError> {
        let config_path = Path::new(&args.config_path);
        let (config_dir, mapping_paths) = read_config(config_path)?;

        let editor_dir = config_dir.join(EDITOR_DIR);
        ensure_dir(&editor_dir)?;

        let commands_path = editor_dir.join("qtiva.d.ts");
        let lang = args
            .lang
            .or_else(|| written_lang(&commands_path))
            .or_else(|| Lang::from_locale(system_locale))
            .unwrap_or(Lang::En);
        write_file(&commands_path, commands(lang))?;
        let (config_schema, mapping_schema) = match lang {
            Lang::En => (qtiva_config::SCHEMA_EN, qtiva_mapping::SCHEMA_EN),
            Lang::Ru => (qtiva_config::SCHEMA_RU, qtiva_mapping::SCHEMA_RU),
        };
        write_file(&editor_dir.join(CONFIG_SCHEMA), config_schema)?;
        write_file(&editor_dir.join(MAPPING_SCHEMA), mapping_schema)?;
        let ids = read_ids(&mapping_paths)?;
        write_ids(config_path, &ids)?;

        let mut report = vec![
            format!("Editor files are written to {}", editor_dir.display()),
            format!("Ids from the mapping files: {}", ids.len()),
        ];
        report.extend(missing_files(&mapping_paths));

        let jsconfig_path = config_dir.join("jsconfig.json");
        if !jsconfig_path.exists() {
            write_file(&jsconfig_path, JSCONFIG)?;
            report.push(format!("Created {}", jsconfig_path.display()));
        } else if !fs::read_to_string(&jsconfig_path).is_ok_and(|text| text.contains(EDITOR_DIR)) {
            report.push(format!(
                "{} is yours and stays as it is: add \"{EDITOR_DIR}/*.d.ts\" to its \"include\"",
                jsconfig_path.display()
            ));
        }

        let schemas = std::iter::once((config_path, CONFIG_SCHEMA)).chain(
            mapping_paths
                .iter()
                .map(|path| (path.as_path(), MAPPING_SCHEMA)),
        );
        for (path, schema) in schemas {
            if fs::read_to_string(path).is_ok_and(|text| !text.contains(SCHEMA_COMMENT)) {
                report.push(format!(
                    "For hints in {} add the first line:",
                    path.display()
                ));
                report.push(schema_line(config_dir, path, schema));
            }
        }

        Ok(Self {
            passed: true,
            report: report.join("\n"),
        })
    }

    fn update_ids(args: UpdateIdsArgs) -> Result<Self, SessionError> {
        let config_path = Path::new(&args.config_path);
        let (config_dir, mapping_paths) = read_config(config_path)?;
        let editor_dir = config_dir.join(EDITOR_DIR);
        if !editor_dir.is_dir() {
            return Ok(Self {
                passed: false,
                report: format!(
                    "No folder {}, to create it: qtiva {} --setup-editor",
                    editor_dir.display(),
                    args.config_path
                ),
            });
        }

        let ids = read_ids(&mapping_paths)?;
        let ids_path = ids_path(config_path);
        let written = written_ids(&ids_path);
        let passed = !args.check || written.as_ref() == Some(&ids);
        let mut report = Vec::new();
        if !args.check {
            write_ids(config_path, &ids)?;
            report.push(format!("Ids from the mapping files: {}", ids.len()));
        } else if passed {
            report.push(format!("{} is up to date", ids_path.display()));
        } else {
            report.push(format!("{} is out of date", ids_path.display()));
            let written = written.unwrap_or_default();
            for (title, from, other) in [("Missing", &ids, &written), ("Extra", &written, &ids)] {
                let ids: Vec<_> = from.difference(other).map(String::as_str).collect();
                if !ids.is_empty() {
                    report.push(format!("{title}: {}", ids.join(", ")));
                }
            }
            report.push(format!(
                "To update: qtiva {} --update-ids",
                args.config_path
            ));
        }
        report.extend(missing_files(&mapping_paths));

        Ok(Self {
            passed,
            report: report.join("\n"),
        })
    }

    /// False when `--check` finds a difference or there is nothing to update yet.
    pub fn passed(&self) -> bool {
        self.passed
    }

    pub fn report(&self) -> &str {
        &self.report
    }
}

/// Take new ids of the mapping files, if the editor files were set up.
pub(crate) fn refresh_ids(
    config_path: &Path,
    mapping_paths: &[PathBuf],
) -> Result<(), SessionError> {
    if config_path.with_file_name(EDITOR_DIR).is_dir() {
        write_ids(config_path, &read_ids(mapping_paths)?)?;
    }
    Ok(())
}

/// The folder of the config and the mapping files of its apps.
fn read_config(config_path: &Path) -> Result<(&Path, Vec<PathBuf>), SessionError> {
    let config_dir = config_path
        .parent()
        .ok_or_else(|| SessionError::NoParentDir(config_path.display().to_string()))?;
    let mapping_paths = qtiva_config::parse_mapping_paths(config_path)?
        .iter()
        .map(|path| config_dir.join(path))
        // Apps may share a file through `copy_of`
        .collect::<BTreeSet<_>>()
        .into_iter()
        .collect();
    Ok((config_dir, mapping_paths))
}

fn missing_files(mapping_paths: &[PathBuf]) -> impl Iterator<Item = String> + '_ {
    mapping_paths
        .iter()
        .filter(|path| !path.is_file())
        .map(|path| format!("No mapping file yet: {}", path.display()))
}

/// Editors look for the schema from the folder of the YAML file.
fn schema_line(config_dir: &Path, yaml_path: &Path, schema: &str) -> String {
    let folders = yaml_path
        .strip_prefix(config_dir)
        .ok()
        .and_then(Path::parent)
        .filter(|path| {
            path.components()
                .all(|part| matches!(part, Component::Normal(_)))
        });
    let editor_dir = match folders {
        Some(folders) => format!("{}{EDITOR_DIR}", "../".repeat(folders.components().count())),
        None => std::path::absolute(config_dir.join(EDITOR_DIR))
            .unwrap_or_else(|_| config_dir.join(EDITOR_DIR))
            .display()
            .to_string(),
    };
    format!("{SCHEMA_COMMENT}{editor_dir}/{schema}")
}

fn commands(lang: Lang) -> &'static str {
    match lang {
        Lang::En => include_str!("editor/qtiva.en.d.ts"),
        Lang::Ru => include_str!("editor/qtiva.ru.d.ts"),
    }
}

/// The language of an existing file, from its "// Language: ru" line.
fn written_lang(path: &Path) -> Option<Lang> {
    let text = fs::read_to_string(path).ok()?;
    let code = text
        .lines()
        .find_map(|line| line.strip_prefix("// Language: "))?;
    Lang::from_code(code)
}

fn read_ids(mapping_paths: &[PathBuf]) -> Result<BTreeSet<String>, SessionError> {
    let mut ids = BTreeSet::new();
    for path in mapping_paths.iter().filter(|path| path.is_file()) {
        for entry in qtiva_mapping::parse_and_validate_mapping(path)? {
            ids.insert(entry.id().to_string());
        }
    }
    Ok(ids)
}

/// Every config of the directory has its own file, TypeScript merges the interfaces.
fn ids_path(config_path: &Path) -> PathBuf {
    let config_name = config_path
        .file_stem()
        .unwrap_or_default()
        .to_string_lossy();
    config_path
        .with_file_name(EDITOR_DIR)
        .join(format!("ids-{config_name}.d.ts"))
}

/// The ids of an existing file, from its "    ok_button: true;" lines.
fn written_ids(path: &Path) -> Option<BTreeSet<String>> {
    let text = fs::read_to_string(path).ok()?;
    let ids = text
        .lines()
        .filter_map(|line| Some(line.trim().strip_suffix(": true;")?.to_string()))
        .collect();
    Some(ids)
}

fn write_ids(config_path: &Path, ids: &BTreeSet<String>) -> Result<(), SessionError> {
    let mut text =
        String::from("// Generated by qtiva from the mapping files, changes are lost.\n\n");
    text.push_str("interface MappingIds {\n");
    for id in ids {
        text.push_str(&format!("    {id}: true;\n"));
    }
    text.push_str("}\n");
    write_file(&ids_path(config_path), &text)
}

fn write_file(path: &Path, text: &str) -> Result<(), SessionError> {
    fs::write(path, text).map_err(|source| SessionError::FileWrite {
        path: path.into(),
        source,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    const CONFIG: &str = r#"
project: demo
apps:
  editor:
    mapping: mappings/editor.yml
    profiles:
      linux:
        path: ${QTIVA_TEST_UNSET_VAR}/editor
  viewer:
    copy_of: editor
    mapping: mappings/viewer.yml
"#;

    fn project() -> (tempfile::TempDir, String) {
        let dir = tempfile::tempdir().unwrap();
        let config_path = dir.path().join("demo.yml");
        fs::write(&config_path, CONFIG).unwrap();
        fs::create_dir(dir.path().join("mappings")).unwrap();
        fs::write(
            dir.path().join("mappings/editor.yml"),
            "- id: ok_button\n  path: \"Window/ok\"\n",
        )
        .unwrap();
        let config_path = config_path.to_string_lossy().into_owned();
        (dir, config_path)
    }

    fn read(dir: &tempfile::TempDir, path: &str) -> String {
        fs::read_to_string(dir.path().join(path)).unwrap()
    }

    /// Declarations without the descriptions.
    fn declarations(text: &str) -> Vec<&str> {
        text.lines()
            .filter(|line| {
                let line = line.trim_start();
                !["/**", "*", "//"].iter().any(|mark| line.starts_with(mark))
            })
            .collect()
    }

    fn names_after(text: &str, before: &str, after: char) -> BTreeSet<String> {
        text.split(before)
            .skip(1)
            .filter_map(|rest| Some(rest.split_once(after)?.0.to_string()))
            .collect()
    }

    #[test]
    fn descriptions_match_the_program() {
        const PROGRAM: &str = include_str!("../../../src/playback/ScriptRunner.cpp");
        let en = declarations(commands(Lang::En));
        assert_eq!(en, declarations(commands(Lang::Ru)));
        let en = en.join("\n");

        let program_commands: BTreeSet<_> = names_after(PROGRAM, "        var ", ' ');
        assert!(program_commands.contains("launch"));
        assert_eq!(names_after(&en, "declare function ", '('), program_commands);

        for (variable, name) in [
            ("mouseButton", "MouseButton"),
            ("changeType", "ChangeType"),
            ("checkState", "CheckState"),
            ("appState", "AppState"),
            ("platform", "Platform"),
        ] {
            let keys = names_after(
                PROGRAM,
                &format!("{variable}.setProperty(QStringLiteral(\""),
                '"',
            );
            assert!(!keys.is_empty(), "{name}");
            let body = names_after(&en, &format!("declare enum {name} {{"), '}');
            let described: BTreeSet<_> = body
                .iter()
                .flat_map(|body| body.split(','))
                .map(|key| key.trim().to_string())
                .filter(|key| !key.is_empty())
                .collect();
            assert_eq!(described, keys, "{name}");
        }
    }

    #[test]
    fn descriptions_name_the_same_classes() {
        // Names in CamelCase, one set per description
        let names = |lang| -> Vec<BTreeSet<&str>> {
            commands(lang)
                .split("/**")
                .skip(1)
                .filter_map(|rest| Some(rest.split_once("*/")?.0))
                .map(|description| {
                    description
                        .split(|c: char| !c.is_ascii_alphanumeric())
                        .filter(|word| word.chars().filter(char::is_ascii_uppercase).count() > 1)
                        .collect()
                })
                .collect()
        };
        assert_eq!(names(Lang::En), names(Lang::Ru));
    }

    #[test]
    fn writes_files_and_keeps_the_language() {
        let (dir, config) = project();
        let args = [config.as_str(), "--setup-editor"];

        let setup = EditorSetup::run(&args, "ru-RU").unwrap();
        assert!(setup.report().contains("viewer.yml"), "{}", setup.report());
        assert_eq!(read(&dir, ".qtiva/qtiva.d.ts"), commands(Lang::Ru));
        assert!(read(&dir, ".qtiva/ids-demo.d.ts").contains("    ok_button: true;\n"));
        assert_eq!(read(&dir, "jsconfig.json"), JSCONFIG);

        EditorSetup::run(&args, "en-US").unwrap();
        assert_eq!(read(&dir, ".qtiva/qtiva.d.ts"), commands(Lang::Ru));

        EditorSetup::run(&[args[0], args[1], "--lang", "en"], "ru-RU").unwrap();
        assert_eq!(read(&dir, ".qtiva/qtiva.d.ts"), commands(Lang::En));
    }

    #[test]
    fn descriptions_name_their_language() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("qtiva.d.ts");
        assert_eq!(written_lang(&path), None);
        for lang in [Lang::En, Lang::Ru] {
            fs::write(&path, commands(lang)).unwrap();
            assert_eq!(written_lang(&path), Some(lang));
        }
    }

    #[test]
    fn keeps_a_foreign_jsconfig() {
        let (dir, config) = project();
        fs::write(dir.path().join("jsconfig.json"), "{}").unwrap();
        let setup = EditorSetup::run(&[&config, "--setup-editor"], "en-US").unwrap();
        assert_eq!(read(&dir, "jsconfig.json"), "{}");
        assert!(setup.report().contains("\".qtiva/*.d.ts\""));
    }

    #[test]
    fn schemas_and_their_lines() {
        const CONFIG_LINE: &str = "# yaml-language-server: $schema=.qtiva/qtiva.schema.json";
        let (dir, config) = project();
        let args = [config.as_str(), "--setup-editor", "--lang", "ru"];

        let setup = EditorSetup::run(&args, "en-US").unwrap();
        assert_eq!(
            read(&dir, ".qtiva/qtiva.schema.json"),
            qtiva_config::SCHEMA_RU
        );
        assert_eq!(
            read(&dir, ".qtiva/mapping.schema.json"),
            qtiva_mapping::SCHEMA_RU
        );
        let lines: Vec<_> = setup.report().lines().collect();
        assert!(lines.contains(&CONFIG_LINE));
        assert!(lines.contains(&"# yaml-language-server: $schema=../.qtiva/mapping.schema.json"));

        fs::write(&config, format!("{CONFIG_LINE}\n{CONFIG}")).unwrap();
        let setup = EditorSetup::run(&args, "en-US").unwrap();
        assert!(!setup.report().contains(CONFIG_LINE));
    }

    #[test]
    fn update_ids_writes_ids_only() {
        let (dir, config) = project();
        let args = [config.as_str(), "--update-ids"];

        let setup = EditorSetup::run(&args, "en-US").unwrap();
        assert!(!setup.passed());
        assert!(setup.report().contains("--setup-editor"));
        assert!(!dir.path().join(EDITOR_DIR).exists());

        fs::create_dir(dir.path().join(EDITOR_DIR)).unwrap();
        let setup = EditorSetup::run(&args, "en-US").unwrap();
        assert!(setup.passed());
        assert!(setup.report().contains("viewer.yml"), "{}", setup.report());
        assert!(read(&dir, ".qtiva/ids-demo.d.ts").contains("    ok_button: true;\n"));
        assert!(!dir.path().join(".qtiva/qtiva.d.ts").exists());
        assert!(!dir.path().join("jsconfig.json").exists());
    }

    #[test]
    fn check_compares_ids() {
        const IDS: &str = ".qtiva/ids-demo.d.ts";
        let (dir, config) = project();
        let ids_path = dir.path().join(IDS);
        let check = || {
            let setup = EditorSetup::run(&[&config, "--update-ids", "--check"], "en-US").unwrap();
            (setup.passed(), setup.report().to_string())
        };

        assert!(!check().0);
        fs::create_dir(dir.path().join(EDITOR_DIR)).unwrap();
        let (passed, report) = check();
        assert!(!passed && report.contains("Missing: ok_button"), "{report}");
        assert!(!ids_path.exists());

        EditorSetup::run(&[&config, "--update-ids"], "en-US").unwrap();
        assert!(check().0);
        fs::write(&ids_path, read(&dir, IDS).replace('\n', "\r\n")).unwrap();
        assert!(check().0);

        fs::write(
            dir.path().join("mappings/editor.yml"),
            "- id: cancel_button\n  path: \"Window/cancel\"\n",
        )
        .unwrap();
        let old = read(&dir, IDS);
        let (passed, report) = check();
        assert!(!passed);
        assert!(report.contains("Missing: cancel_button"), "{report}");
        assert!(report.contains("Extra: ok_button"), "{report}");
        assert_eq!(read(&dir, IDS), old);
    }

    #[test]
    fn refresh_only_after_setup() {
        let (dir, config) = project();
        let config = Path::new(&config);
        let mappings = [dir.path().join("mappings/editor.yml")];
        refresh_ids(config, &mappings).unwrap();
        assert!(!dir.path().join(EDITOR_DIR).exists());

        fs::create_dir(dir.path().join(EDITOR_DIR)).unwrap();
        refresh_ids(config, &mappings).unwrap();
        assert!(read(&dir, ".qtiva/ids-demo.d.ts").contains("ok_button"));
    }
}
