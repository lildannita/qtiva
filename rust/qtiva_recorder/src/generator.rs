use crate::{
    error::RecordError,
    records::{EventType, RecordData, RecordEntry, RecordedAction},
};

use chrono::{Datelike, Local, Timelike};
use deunicode::deunicode;
use serde_json::{Map, Number, Value};
use std::{
    collections::{BTreeMap, BTreeSet, HashMap},
    fs::{self, OpenOptions},
    io::Write,
    path::{Path, PathBuf},
};

use qtiva_common::{quoted_str, Platform};
use qtiva_config::{parse_index_spec, IndexSpec, TextIndexBehavior, ValidatedRecordProfile};
use qtiva_mapping::MappingEntry;

#[derive(Debug, Clone)]
pub struct GenerateJsOptions<'a> {
    pub project_name: &'a str,
    pub record_profile_name: &'a str,
    pub host_platform: Platform,
    pub record_profile: &'a ValidatedRecordProfile,
    pub existing_mappings: &'a BTreeMap<String, Vec<MappingEntry>>,
    pub mapping_paths: &'a BTreeMap<String, PathBuf>,
}

#[derive(Debug, Clone)]
pub struct GeneratedRecording {
    script_path: PathBuf,
    script_text: String,
    new_mapping_entries: BTreeMap<PathBuf, Vec<MappingEntry>>,
}

impl GeneratedRecording {
    pub fn script_path(&self) -> &Path {
        &self.script_path
    }

    pub fn script_text(&self) -> &str {
        &self.script_text
    }

    pub fn new_mapping_entries(&self) -> &BTreeMap<PathBuf, Vec<MappingEntry>> {
        &self.new_mapping_entries
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum MouseButtonArg {
    NoButton,
    LeftButton,
    RightButton,
    MiddleButton,
    BackButton,
    ForwardButton,
}

impl MouseButtonArg {
    fn parse(action: &str, value: &str) -> Result<Self, RecordError> {
        match value {
            "NoButton" => Ok(Self::NoButton),
            "LeftButton" => Ok(Self::LeftButton),
            "RightButton" => Ok(Self::RightButton),
            "MiddleButton" => Ok(Self::MiddleButton),
            "BackButton" => Ok(Self::BackButton),
            "ForwardButton" => Ok(Self::ForwardButton),
            _ => Err(RecordError::InvalidEnumValue {
                action: action.into(),
                param: "button",
                value: value.into(),
            }),
        }
    }

    fn render(self) -> &'static str {
        match self {
            Self::NoButton => "MouseButton.NoButton",
            Self::LeftButton => "MouseButton.LeftButton",
            Self::RightButton => "MouseButton.RightButton",
            Self::MiddleButton => "MouseButton.MiddleButton",
            Self::BackButton => "MouseButton.BackButton",
            Self::ForwardButton => "MouseButton.ForwardButton",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum CheckStateArg {
    Unchecked,
    PartiallyChecked,
    Checked,
}

impl CheckStateArg {
    fn parse(action: &str, value: &str) -> Result<Self, RecordError> {
        match value {
            "Unchecked" => Ok(Self::Unchecked),
            "PartiallyChecked" => Ok(Self::PartiallyChecked),
            "Checked" => Ok(Self::Checked),
            _ => Err(RecordError::InvalidEnumValue {
                action: action.into(),
                param: "check_state",
                value: value.into(),
            }),
        }
    }

    fn render(self) -> &'static str {
        match self {
            Self::Unchecked => "CheckState.Unchecked",
            Self::PartiallyChecked => "CheckState.PartiallyChecked",
            Self::Checked => "CheckState.Checked",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum ChangeTypeArg {
    Up,
    DblUp,
    Down,
    DblDown,
    SingleStepAdd,
    SingleStepSub,
    PageStepAdd,
    PageStepSub,
    ToMinimum,
    ToMaximum,
}

impl ChangeTypeArg {
    fn parse(action: &str, value: &str) -> Result<Self, RecordError> {
        match value {
            "Up" => Ok(Self::Up),
            "DblUp" => Ok(Self::DblUp),
            "Down" => Ok(Self::Down),
            "DblDown" => Ok(Self::DblDown),
            "SingleStepAdd" => Ok(Self::SingleStepAdd),
            "SingleStepSub" => Ok(Self::SingleStepSub),
            "PageStepAdd" => Ok(Self::PageStepAdd),
            "PageStepSub" => Ok(Self::PageStepSub),
            "ToMinimum" => Ok(Self::ToMinimum),
            "ToMaximum" => Ok(Self::ToMaximum),
            _ => Err(RecordError::InvalidEnumValue {
                action: action.into(),
                param: "type",
                value: value.into(),
            }),
        }
    }

    fn render(self) -> &'static str {
        match self {
            Self::Up => "ChangeType.Up",
            Self::DblUp => "ChangeType.DblUp",
            Self::Down => "ChangeType.Down",
            Self::DblDown => "ChangeType.DblDown",
            Self::SingleStepAdd => "ChangeType.SingleStepAdd",
            Self::SingleStepSub => "ChangeType.SingleStepSub",
            Self::PageStepAdd => "ChangeType.PageStepAdd",
            Self::PageStepSub => "ChangeType.PageStepSub",
            Self::ToMinimum => "ChangeType.ToMinimum",
            Self::ToMaximum => "ChangeType.ToMaximum",
        }
    }
}

#[derive(Debug, Clone, PartialEq)]
enum JsArg {
    String(String),
    Number(Number),
    Bool(bool),
    EnumExpr(&'static str),
    /// A JSON value written as a JS literal (for example: an item view position ([0, 1]))
    Data(Value),
    /// The cell ranges of setSelection(), each with the keys in the order a
    /// person reads them: [{parent: [0], rows: [1, 4], columns: "ALL"}]
    CellRanges(Vec<Map<String, Value>>),
}

impl JsArg {
    fn render(&self) -> String {
        match self {
            JsArg::String(value) => quoted_str(value),
            JsArg::Number(value) => value.to_string(),
            JsArg::Bool(value) => value.to_string(),
            JsArg::EnumExpr(value) => (*value).to_string(),
            JsArg::Data(value) => render_data(value),
            JsArg::CellRanges(ranges) => render_cell_ranges(ranges),
        }
    }
}

/// The keys of a cell range of setSelection(), in the order they are written
const CELL_RANGE_KEYS: [&str; 3] = ["parent", "rows", "columns"];

fn render_cell_ranges(ranges: &[Map<String, Value>]) -> String {
    let ranges: Vec<String> = ranges
        .iter()
        .map(|range| {
            let fields: Vec<String> = CELL_RANGE_KEYS
                .iter()
                .filter_map(|key| {
                    range
                        .get(*key)
                        .map(|value| format!("{}: {}", key, render_data(value)))
                })
                .collect();
            format!("{{{}}}", fields.join(", "))
        })
        .collect();
    format!("[{}]", ranges.join(", "))
}

fn render_data(value: &Value) -> String {
    match value {
        Value::Null => "null".to_string(),
        Value::Bool(value) => value.to_string(),
        Value::Number(value) => value.to_string(),
        Value::String(value) => quoted_str(value),
        Value::Array(items) => {
            let items: Vec<String> = items.iter().map(render_data).collect();
            format!("[{}]", items.join(", "))
        }
        Value::Object(fields) => {
            let fields: Vec<String> = fields
                .iter()
                .map(|(key, value)| {
                    // A plain "__proto__" key sets the prototype in a JS literal
                    if key == "__proto__" {
                        format!("[{}]: {}", quoted_str(key), render_data(value))
                    } else {
                        format!("{}: {}", quoted_str(key), render_data(value))
                    }
                })
                .collect();
            format!("{{{}}}", fields.join(", "))
        }
    }
}

#[derive(Debug, Clone)]
struct LiveInstance {
    app_id: String,
    _profile_key: String,
    js_var: String,
}

#[derive(Debug, Clone)]
struct MappingState {
    first_id_by_path: HashMap<String, String>,
    generated_id_by_path: HashMap<String, String>,
    used_ids: BTreeSet<String>,
    new_entries: Vec<MappingEntry>,
}

impl MappingState {
    fn new(existing: &[MappingEntry]) -> Self {
        let mut first_id_by_path = HashMap::new();
        let mut used_ids = BTreeSet::new();
        for entry in existing {
            used_ids.insert(entry.id().to_string());
            first_id_by_path
                .entry(entry.path().to_string())
                .or_insert_with(|| entry.id().to_string());
        }
        Self {
            first_id_by_path,
            generated_id_by_path: HashMap::new(),
            used_ids,
            new_entries: Vec::new(),
        }
    }

    fn resolve_id(&mut self, path: &str, target_hint: Option<&str>) -> String {
        if let Some(existing) = self.first_id_by_path.get(path) {
            return existing.clone();
        }
        if let Some(existing) = self.generated_id_by_path.get(path) {
            return existing.clone();
        }

        // A mapping id is at most 128 characters, "_2" and so on included
        const MAX_BASE_LEN: usize = 64;
        let mut base = target_hint
            .and_then(|hint| sanitize_identifier(&transliterate(hint)))
            .unwrap_or_else(|| fallback_base_id(path));
        base.truncate(MAX_BASE_LEN);
        let id = allocate_unique_id(&mut self.used_ids, &base);
        self.generated_id_by_path
            .insert(path.to_string(), id.clone());
        self.new_entries.push(MappingEntry::new(
            id.clone(),
            path.to_string(),
            clean_description(target_hint.unwrap_or_default()),
        ));
        id
    }
}

#[derive(Debug, Clone)]
enum ScriptItem {
    Launch {
        js_var: String,
        app_id: String,
        profile_key: Option<String>,
    },
    Close {
        js_var: String,
        by_app: bool,
    },
    Use {
        js_var: String,
    },
    Action {
        instance_id: String,
        rendered_call: String,
        commented: bool,
        cycle_safe: bool,
    },
    Verify {
        rendered_call: String,
    },
    Comment {
        text: String,
        is_block: bool,
    },
    Raw {
        text: String,
    },
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum RenderKind {
    Launch,
    Close,
    Use,
    Other,
    Comment,
}

pub fn generate_and_write_script(
    data: &RecordData,
    options: &GenerateJsOptions<'_>,
) -> Result<GeneratedRecording, RecordError> {
    let (script_text, new_mapping_entries) = render_script_with_mappings(data, options)?;
    let script_path = write_script_file(&script_text, options)?;
    Ok(GeneratedRecording {
        script_path,
        script_text,
        new_mapping_entries,
    })
}

fn render_script_with_mappings(
    data: &RecordData,
    options: &GenerateJsOptions<'_>,
) -> Result<(String, BTreeMap<PathBuf, Vec<MappingEntry>>), RecordError> {
    let mut mapping_states: BTreeMap<&Path, MappingState> = BTreeMap::new();
    for (app_id, path) in options.mapping_paths {
        mapping_states.entry(path).or_insert_with(|| {
            let existing = options.existing_mappings.get(app_id);
            MappingState::new(existing.map_or(&[], Vec::as_slice))
        });
    }

    let mut live_instances: HashMap<String, LiveInstance> = HashMap::new();
    let mut used_js_vars = BTreeSet::new();
    let mut current_instance_id: Option<String> = None;
    let mut items = Vec::new();

    for entry in data.entries() {
        match entry {
            RecordEntry::ScriptEvent(event) => match event.event_type {
                EventType::Launch => {
                    if live_instances.contains_key(&event.instance_id) {
                        return Err(RecordError::DuplicateLaunch {
                            instance_id: event.instance_id.clone(),
                        });
                    }
                    let base_var = sanitize_identifier(&event.instance_id)
                        .or_else(|| sanitize_identifier(&event.app_id))
                        .unwrap_or_else(|| "app".to_string());
                    let js_var = allocate_unique_id(&mut used_js_vars, &base_var);
                    live_instances.insert(
                        event.instance_id.clone(),
                        LiveInstance {
                            app_id: event.app_id.clone(),
                            _profile_key: event.profile_key.clone(),
                            js_var: js_var.clone(),
                        },
                    );
                    // Without the platform the script plays on any platform: a profile
                    // suffix is kept ("macos-debug" -> "debug"), a bare platform is dropped
                    let profile_key = if options.record_profile.platform_in_launch {
                        Some(event.profile_key.clone())
                    } else {
                        Platform::from_profile(&event.profile_key)
                            .and_then(|(_, suffix)| suffix)
                            .map(|suffix| suffix.trim_start_matches('-').to_string())
                    };
                    items.push(ScriptItem::Launch {
                        js_var,
                        app_id: event.app_id.clone(),
                        profile_key,
                    });
                }
                EventType::Close | EventType::ClosedByApp => {
                    let live = live_instances.remove(&event.instance_id).ok_or_else(|| {
                        RecordError::MissingLiveInstance {
                            instance_id: event.instance_id.clone(),
                        }
                    })?;
                    if current_instance_id.as_deref() == Some(event.instance_id.as_str()) {
                        current_instance_id = None;
                    }
                    items.push(ScriptItem::Close {
                        js_var: live.js_var,
                        by_app: event.event_type == EventType::ClosedByApp,
                    });
                }
            },
            RecordEntry::Comment(comment) => items.push(ScriptItem::Comment {
                text: comment.text.clone(),
                is_block: comment.is_block,
            }),
            RecordEntry::Action(action) => {
                let live = live_instances.get(&action.instance_id).ok_or_else(|| {
                    RecordError::MissingLiveInstance {
                        instance_id: action.instance_id.clone(),
                    }
                })?;
                if current_instance_id.as_deref() != Some(action.instance_id.as_str()) {
                    items.push(ScriptItem::Use {
                        js_var: live.js_var.clone(),
                    });
                    current_instance_id = Some(action.instance_id.clone());
                }
                let mapping_state = mapping_states
                    .get_mut(options.mapping_paths[&live.app_id].as_path())
                    .expect("every mapping file has a state");
                let rendered = render_action(action, mapping_state, options.record_profile)?;
                items.push(rendered);
            }
            RecordEntry::Verification(verification) => {
                let live = live_instances
                    .get(&verification.instance_id)
                    .ok_or_else(|| RecordError::MissingLiveInstance {
                        instance_id: verification.instance_id.clone(),
                    })?;
                if current_instance_id.as_deref() != Some(verification.instance_id.as_str()) {
                    items.push(ScriptItem::Use {
                        js_var: live.js_var.clone(),
                    });
                    current_instance_id = Some(verification.instance_id.clone());
                }
                let mapping_state = mapping_states
                    .get_mut(options.mapping_paths[&live.app_id].as_path())
                    .expect("every mapping file has a state");
                let target_id = mapping_state.resolve_id(&verification.target_path, None);
                let value: Value = serde_json::from_str(&verification.value).map_err(|source| {
                    RecordError::InvalidVerificationValue {
                        property: verification.property.clone(),
                        source,
                    }
                })?;
                items.push(ScriptItem::Verify {
                    rendered_call: format!(
                        "verify({}, {}, {});",
                        quoted_str(&target_id),
                        quoted_str(&verification.property),
                        render_data(&value)
                    ),
                });
            }
        }
    }

    let items = maybe_compact_cycles(items, options.record_profile);
    let script_text = render_items(&items, options.record_profile.indent_width);
    let new_mapping_entries = mapping_states
        .into_iter()
        .filter_map(|(path, state)| {
            if state.new_entries.is_empty() {
                None
            } else {
                Some((path.to_path_buf(), state.new_entries))
            }
        })
        .collect();
    Ok((script_text, new_mapping_entries))
}

fn render_action(
    action: &RecordedAction,
    mapping_state: &mut MappingState,
    profile: &ValidatedRecordProfile,
) -> Result<ScriptItem, RecordError> {
    let params_value: Value = serde_json::from_str(&action.json_params).map_err(|source| {
        RecordError::InvalidJsonParams {
            action: action.action.clone(),
            source,
        }
    })?;
    let params = params_value
        .as_object()
        .ok_or_else(|| RecordError::ParamsMustBeObject {
            action: action.action.clone(),
        })?;

    let target_hint = get_optional_string(params, &action.action, "target_hint")?;
    let commented = get_optional_bool(params, &action.action, "commented")?.unwrap_or(false);
    let target_id = mapping_state.resolve_id(&action.target_path, target_hint.as_deref());
    let mut args = vec![JsArg::String(target_id)];

    let cycle_safe = match action.action.as_str() {
        "mouseClick" | "mouseDblClick" => {
            let button = MouseButtonArg::parse(
                &action.action,
                &get_required_string(params, &action.action, "button")?,
            )?;
            args.push(JsArg::EnumExpr(button.render()));
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "x")?.clone(),
            ));
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "y")?.clone(),
            ));
            push_modifiers_arg(&mut args, params, &action.action)?;
            true
        }
        "touchClick" | "touchDblClick" => {
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "x")?.clone(),
            ));
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "y")?.clone(),
            ));
            true
        }
        "buttonPress" | "buttonClick" | "buttonDblClick" | "mouseAreaPress" | "mouseAreaClick"
        | "mouseAreaDblClick" => {
            push_modifiers_arg(&mut args, params, &action.action)?;
            true
        }
        "buttonHold" | "mouseAreaHold" => {
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "hold_ms")?.clone(),
            ));
            true
        }
        "mouseHold" => {
            let button = MouseButtonArg::parse(
                &action.action,
                &get_required_string(params, &action.action, "button")?,
            )?;
            args.push(JsArg::EnumExpr(button.render()));
            for key in ["x", "y", "hold_ms"] {
                args.push(JsArg::Number(
                    get_required_number(params, &action.action, key)?.clone(),
                ));
            }
            true
        }
        "touchHold" => {
            for key in ["x", "y", "hold_ms"] {
                args.push(JsArg::Number(
                    get_required_number(params, &action.action, key)?.clone(),
                ));
            }
            true
        }
        "clickOutside" => {
            let button = MouseButtonArg::parse(
                &action.action,
                &get_required_string(params, &action.action, "button")?,
            )?;
            if !matches!(button, MouseButtonArg::LeftButton) {
                args.push(JsArg::EnumExpr(button.render()));
            }
            true
        }
        "clearSelection" | "closeWindow" | "closeDialog" => true,
        "checkButton" => {
            // A tristate check box is recorded with its check state instead of `checked`
            match get_optional_string(params, &action.action, "check_state")? {
                Some(state) => args.push(JsArg::EnumExpr(
                    CheckStateArg::parse(&action.action, &state)?.render(),
                )),
                None => args.push(JsArg::Bool(get_required_bool(
                    params,
                    &action.action,
                    "checked",
                )?)),
            }
            false
        }
        "selectItem" | "selectTabItem" => {
            push_text_index_args(
                &mut args,
                params,
                &action.action,
                "index",
                "text",
                profile.text_index_behavior,
            )?;
            false
        }
        "selectViewItem" => {
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "index")?.clone(),
            ));
            false
        }
        "delegateClick" | "delegateDblClick" | "expandDelegate" | "collapseDelegate" => {
            let position_pushed = push_text_index_args(
                &mut args,
                params,
                &action.action,
                "indexPath",
                "text",
                profile.text_index_behavior,
            )?;
            if position_pushed {
                push_column_arg(&mut args, params, &action.action)?;
            }
            true
        }
        "undoCommand" => {
            // A text alone picks the first row with it on playback, and an undo
            // list repeats texts (one "Add item" for each item added): where the
            // profile writes the text alone, the row goes with it
            let behavior = match profile.text_index_behavior {
                TextIndexBehavior::OnlyText => TextIndexBehavior::TextIndex,
                behavior => behavior,
            };
            push_text_index_args(&mut args, params, &action.action, "index", "text", behavior)?;
            false
        }
        "setSelection" => {
            args.push(get_required_cell_ranges(params, &action.action)?);
            if let Some(current) = get_optional_position(params, &action.action, "indexPath")? {
                args.push(current);
                push_column_arg(&mut args, params, &action.action)?;
            }
            false
        }
        "setValue" => {
            args.push(get_required_string_or_number(
                params,
                &action.action,
                "value",
            )?);
            if let Some(second) = get_optional_number(params, &action.action, "secondValue")? {
                args.push(JsArg::Number(second.clone()));
            }
            false
        }
        "changeValue" => {
            let change_type = ChangeTypeArg::parse(
                &action.action,
                &get_required_string(params, &action.action, "type")?,
            )?;
            args.push(JsArg::EnumExpr(change_type.render()));
            true
        }
        "setText" => {
            args.push(JsArg::String(get_required_string(
                params,
                &action.action,
                "text",
            )?));
            if let Some(position) = get_optional_position(params, &action.action, "indexPath")? {
                args.push(position);
                push_column_arg(&mut args, params, &action.action)?;
            }
            false
        }
        "keyEvent" => {
            args.push(JsArg::String(get_required_string(
                params,
                &action.action,
                "key",
            )?));
            // A key pressed in the editor of a cell goes to the view and the cell
            if let Some(position) = get_optional_position(params, &action.action, "indexPath")? {
                args.push(position);
                push_column_arg(&mut args, params, &action.action)?;
            }
            false
        }
        "triggerAction" => {
            if let Some(checked) = get_optional_bool(params, &action.action, "checked")? {
                args.push(JsArg::Bool(checked));
            }
            false
        }
        "wheelEvent" => {
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "dx")?.clone(),
            ));
            args.push(JsArg::Number(
                get_required_number(params, &action.action, "dy")?.clone(),
            ));
            if let Some(angle_dx) = get_optional_number(params, &action.action, "angleDx")? {
                args.push(JsArg::Number(angle_dx.clone()));
                args.push(JsArg::Number(
                    get_required_number(params, &action.action, "angleDy")?.clone(),
                ));
            }
            push_modifiers_arg(&mut args, params, &action.action)?;
            true
        }
        other => {
            return Err(RecordError::UnsupportedAction {
                action: other.to_string(),
            });
        }
    };

    let rendered_call = format!(
        "{}({});",
        action.action,
        args.iter()
            .map(JsArg::render)
            .collect::<Vec<_>>()
            .join(", ")
    );

    Ok(ScriptItem::Action {
        instance_id: action.instance_id.clone(),
        rendered_call,
        commented,
        cycle_safe,
    })
}

/// Modifiers held during a mouse action ("Ctrl+Shift"). Always the last argument, so a call
/// without them keeps its short form.
fn push_modifiers_arg(
    args: &mut Vec<JsArg>,
    params: &Map<String, Value>,
    action: &str,
) -> Result<(), RecordError> {
    if let Some(modifiers) = get_optional_string(params, action, "modifiers")? {
        args.push(JsArg::String(modifiers));
    }
    Ok(())
}

/// An index or an item view position: a number (list row) or an array of
/// numbers (table cell, tree path)
fn get_optional_position(
    params: &Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<Option<JsArg>, RecordError> {
    match params.get(key) {
        Some(Value::Number(value)) => Ok(Some(JsArg::Number(value.clone()))),
        Some(value @ Value::Array(items)) if items.iter().all(Value::is_number) => {
            Ok(Some(JsArg::Data(value.clone())))
        }
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Ok(None),
    }
}

/// The selection of setSelection(): a non-empty array of cell ranges, which
/// the agent has already put in the form a script takes. Every range has
/// rows, and no key a script does not know.
fn get_required_cell_ranges(
    params: &Map<String, Value>,
    action: &str,
) -> Result<JsArg, RecordError> {
    let invalid = || RecordError::InvalidParamType {
        action: action.into(),
        param: "cells",
    };
    let items = match params.get("cells") {
        Some(Value::Array(items)) if !items.is_empty() => items,
        Some(_) => return Err(invalid()),
        None => {
            return Err(RecordError::MissingParam {
                action: action.into(),
                param: "cells",
            })
        }
    };
    items
        .iter()
        .map(|item| match item {
            Value::Object(range)
                if range.contains_key("rows")
                    && range
                        .keys()
                        .all(|key| CELL_RANGE_KEYS.contains(&key.as_str())) =>
            {
                Ok(range.clone())
            }
            _ => Err(invalid()),
        })
        .collect::<Result<Vec<_>, _>>()
        .map(JsArg::CellRanges)
}

/// The tree column goes after the position it belongs to; it is recorded
/// only when it is not the first one
fn push_column_arg(
    args: &mut Vec<JsArg>,
    params: &Map<String, Value>,
    action: &str,
) -> Result<(), RecordError> {
    if let Some(column) = get_optional_number(params, action, "column")? {
        args.push(JsArg::Number(column.clone()));
    }
    Ok(())
}

/// Returns whether the index went into the arguments (it does not when the
/// text stands for it), so that arguments tied to the index can follow it
fn push_text_index_args(
    args: &mut Vec<JsArg>,
    params: &Map<String, Value>,
    action: &str,
    index_key: &'static str,
    text_key: &'static str,
    behavior: TextIndexBehavior,
) -> Result<bool, RecordError> {
    let index_value = get_optional_position(params, action, index_key)?;
    let text_value = match params.get(text_key) {
        Some(Value::String(value)) => Some(JsArg::String(value.clone())),
        Some(_) => {
            return Err(RecordError::InvalidParamType {
                action: action.into(),
                param: text_key,
            });
        }
        None => None,
    };

    let index_pushed = match behavior {
        TextIndexBehavior::OnlyIndex => index_value.is_some(),
        TextIndexBehavior::OnlyText => text_value.is_none() && index_value.is_some(),
        TextIndexBehavior::TextIndex => index_value.is_some(),
    };
    match behavior {
        TextIndexBehavior::OnlyIndex => {
            if let Some(arg) = index_value.or(text_value) {
                args.push(arg);
            } else {
                return Err(RecordError::MissingParam {
                    action: action.into(),
                    param: index_key,
                });
            }
        }
        TextIndexBehavior::OnlyText => {
            if let Some(arg) = text_value.or(index_value) {
                args.push(arg);
            } else {
                return Err(RecordError::MissingParam {
                    action: action.into(),
                    param: text_key,
                });
            }
        }
        TextIndexBehavior::TextIndex => {
            if let Some(arg) = text_value.clone() {
                args.push(arg);
            }
            if let Some(arg) = index_value.clone() {
                args.push(arg);
            }
            if text_value.is_none() && index_value.is_none() {
                return Err(RecordError::MissingParam {
                    action: action.into(),
                    param: index_key,
                });
            }
        }
    }

    Ok(index_pushed)
}

fn maybe_compact_cycles(
    items: Vec<ScriptItem>,
    profile: &ValidatedRecordProfile,
) -> Vec<ScriptItem> {
    if !profile.generate_cycles || profile.cycle_min_count < 2 {
        return items;
    }

    let mut out = Vec::new();
    let mut index = 0usize;
    while index < items.len() {
        let can_cycle = match &items[index] {
            ScriptItem::Action {
                commented: false,
                cycle_safe: true,
                ..
            } => true,
            _ => false,
        };
        if !can_cycle {
            out.push(items[index].clone());
            index += 1;
            continue;
        }

        let mut len = 1usize;
        while index + len < items.len() {
            match (&items[index], &items[index + len]) {
                (
                    ScriptItem::Action {
                        instance_id: lhs_instance,
                        rendered_call: lhs_call,
                        commented: false,
                        cycle_safe: true,
                    },
                    ScriptItem::Action {
                        instance_id: rhs_instance,
                        rendered_call: rhs_call,
                        commented: false,
                        cycle_safe: true,
                    },
                ) if lhs_instance == rhs_instance && lhs_call == rhs_call => len += 1,
                _ => break,
            }
        }

        if len >= profile.cycle_min_count as usize {
            let call = match &items[index] {
                ScriptItem::Action { rendered_call, .. } => rendered_call.clone(),
                _ => unreachable!(),
            };
            let indent = " ".repeat(profile.indent_width as usize);
            out.push(ScriptItem::Raw {
                text: format!("for (let i = 0; i < {len}; ++i) {{\n{indent}{call}\n}}"),
            });
        } else {
            out.extend(items[index..index + len].iter().cloned());
        }
        index += len;
    }
    out
}

fn render_items(items: &[ScriptItem], indent_width: u32) -> String {
    let mut output = String::new();
    let mut prev_kind: Option<RenderKind> = None;

    for item in items {
        let kind = item_kind(item);
        let needs_blank = match (prev_kind, kind) {
            (None, _) => false,

            (_, RenderKind::Use) => true,

            (Some(RenderKind::Launch), RenderKind::Launch) => false,
            (Some(_), RenderKind::Launch) => true,

            (Some(RenderKind::Close), RenderKind::Close) => false,

            (Some(RenderKind::Launch), RenderKind::Other | RenderKind::Close) => true,
            (Some(RenderKind::Other | RenderKind::Use), RenderKind::Close) => true,

            _ => false,
        };
        if needs_blank && !output.is_empty() && !output.ends_with("\n\n") {
            output.push('\n');
        }
        render_item_into(item, indent_width, &mut output);
        prev_kind = Some(kind);
    }

    output
}

fn render_item_into(item: &ScriptItem, indent_width: u32, output: &mut String) {
    match item {
        ScriptItem::Launch {
            js_var,
            app_id,
            profile_key,
        } => match profile_key {
            Some(profile_key) => output.push_str(&format!(
                "let {} = launch({}, {});\n",
                js_var,
                quoted_str(app_id),
                quoted_str(profile_key)
            )),
            None => output.push_str(&format!(
                "let {} = launch({});\n",
                js_var,
                quoted_str(app_id)
            )),
        },
        ScriptItem::Close { js_var, by_app } => {
            let function = if *by_app { "waitForClose" } else { "close" };
            output.push_str(&format!("{}({});\n", function, js_var));
        }
        ScriptItem::Use { js_var } => {
            output.push_str(&format!("use({});\n", js_var));
        }
        ScriptItem::Action {
            rendered_call,
            commented,
            ..
        } => {
            if *commented {
                output.push_str("// ");
                output.push_str(rendered_call);
                output.push('\n');
            } else {
                output.push_str(rendered_call);
                output.push('\n');
            }
        }
        ScriptItem::Verify { rendered_call, .. } => {
            output.push_str(rendered_call);
            output.push('\n');
        }
        ScriptItem::Comment { text, is_block } => {
            if *is_block {
                render_block_comment(text, output);
            } else {
                render_line_comment(text, output);
            }
        }
        ScriptItem::Raw { text } => {
            for line in text.lines() {
                output.push_str(line);
                output.push('\n');
            }
        }
    }
    let _ = indent_width;
}

fn render_line_comment(text: &str, output: &mut String) {
    for line in normalize_comment_lines(text) {
        output.push_str("//");
        if !line.is_empty() {
            output.push(' ');
            output.push_str(&line);
        }
        output.push('\n');
    }
}

fn render_block_comment(text: &str, output: &mut String) {
    output.push_str("/*\n");
    for line in normalize_comment_lines(text) {
        output.push_str(" *");
        if !line.is_empty() {
            output.push(' ');
            output.push_str(&line.replace("*/", "*\\/"));
        }
        output.push('\n');
    }
    output.push_str(" */\n");
}

fn normalize_comment_lines(text: &str) -> Vec<String> {
    text.replace("\r\n", "\n")
        .replace('\r', "\n")
        .split('\n')
        .map(|line| line.to_string())
        .collect()
}

fn item_kind(item: &ScriptItem) -> RenderKind {
    match item {
        ScriptItem::Launch { .. } => RenderKind::Launch,
        ScriptItem::Close { .. } => RenderKind::Close,
        ScriptItem::Use { .. } => RenderKind::Use,
        ScriptItem::Comment { .. } => RenderKind::Comment,
        ScriptItem::Action { .. } | ScriptItem::Verify { .. } | ScriptItem::Raw { .. } => {
            RenderKind::Other
        }
    }
}

fn write_script_file(
    script_text: &str,
    options: &GenerateJsOptions<'_>,
) -> Result<PathBuf, RecordError> {
    let dir = &options.record_profile.output_dir;
    fs::create_dir_all(dir).map_err(|source| RecordError::OutputDirIo {
        path: dir.clone(),
        source,
    })?;

    let now = Local::now();
    let date = format!("{:04}-{:02}-{:02}", now.year(), now.month(), now.day());
    let time = format!("{:02}-{:02}-{:02}", now.hour(), now.minute(), now.second());
    let datetime = format!("{}_{}", date, time);
    let timestamp = now.timestamp().to_string();

    let template = &options.record_profile.script_template;
    let mut materialized = template.clone();
    materialized = materialized.replace("{timestamp}", &timestamp);
    materialized = materialized.replace("{date}", &date);
    materialized = materialized.replace("{time}", &time);
    materialized = materialized.replace("{datetime}", &datetime);
    materialized = materialized.replace(
        "{project}",
        &sanitize_filename_component(options.project_name),
    );
    materialized = materialized.replace(
        "{record_profile}",
        &sanitize_filename_component(options.record_profile_name),
    );
    materialized = materialized.replace(
        "{platform}",
        &sanitize_filename_component(options.host_platform.as_ref()),
    );

    let path = allocate_script_path(dir, template, &materialized)?;
    let mut file = OpenOptions::new()
        .create_new(true)
        .write(true)
        .open(&path)
        .map_err(|source| RecordError::ScriptWrite {
            path: path.clone(),
            source,
        })?;
    file.write_all(script_text.as_bytes())
        .map_err(|source| RecordError::ScriptWrite {
            path: path.clone(),
            source,
        })?;
    Ok(path)
}

fn allocate_script_path(
    dir: &Path,
    template: &str,
    materialized: &str,
) -> Result<PathBuf, RecordError> {
    if materialized.trim().is_empty() {
        return Err(RecordError::EmptyGeneratedFilename {
            template: template.to_string(),
        });
    }
    let index_spec =
        parse_index_spec(template).expect("expected already validated script_template option");

    if let Some(index_spec) = index_spec {
        let max_index = scan_max_index(dir, materialized, &index_spec)?;
        let replacement = format_index(max_index.saturating_add(1).max(1), index_spec.width());
        Ok(dir.join(materialized.replacen(index_spec.placeholder(), &replacement, 1)))
    } else {
        let candidate = dir.join(materialized);
        if !candidate.exists() {
            return Ok(candidate);
        }
        let file_name = candidate
            .file_name()
            .and_then(|name| name.to_str())
            .ok_or_else(|| RecordError::EmptyGeneratedFilename {
                template: template.to_string(),
            })?
            .to_string();
        let (stem, ext) = split_filename(&file_name);
        let mut suffix = 2usize;
        loop {
            let next_name = if ext.is_empty() {
                format!("{}_{}", stem, suffix)
            } else {
                format!("{}_{}.{}", stem, suffix, ext)
            };
            let next_candidate = dir.join(next_name);
            if !next_candidate.exists() {
                return Ok(next_candidate);
            }
            suffix += 1;
        }
    }
}

fn scan_max_index(
    dir: &Path,
    materialized: &str,
    index_spec: &IndexSpec,
) -> Result<usize, RecordError> {
    let Some(open_pos) = materialized.find(index_spec.placeholder()) else {
        return Ok(0);
    };
    let prefix = &materialized[..open_pos];
    let suffix = &materialized[open_pos + index_spec.placeholder().len()..];
    let mut max_index = 0usize;
    let entries = fs::read_dir(dir).map_err(|source| RecordError::OutputDirScan {
        path: dir.to_path_buf(),
        source,
    })?;
    let index_spec_width = index_spec.width();
    for entry in entries {
        let entry = entry.map_err(|source| RecordError::OutputDirScan {
            path: dir.to_path_buf(),
            source,
        })?;
        let name = entry.file_name();
        let name = name.to_string_lossy();
        if !name.starts_with(prefix) || !name.ends_with(suffix) {
            continue;
        }
        let middle = &name[prefix.len()..name.len() - suffix.len()];
        if middle.is_empty() || !middle.chars().all(|ch| ch.is_ascii_digit()) {
            continue;
        }

        // A number that outgrew the width is longer: 1000 with {index:03}
        if middle.len() < index_spec_width {
            continue;
        }
        if let Ok(value) = middle.parse::<usize>() {
            max_index = max_index.max(value);
        }
    }
    Ok(max_index)
}

fn format_index(value: usize, width: usize) -> String {
    if width == 0 {
        value.to_string()
    } else {
        format!("{:0width$}", value, width = width)
    }
}

fn split_filename(file_name: &str) -> (&str, &str) {
    match file_name.rsplit_once('.') {
        Some((stem, ext)) if !stem.is_empty() && !ext.is_empty() => (stem, ext),
        _ => (file_name, ""),
    }
}

fn get_required_string(
    params: &Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<String, RecordError> {
    match params.get(key) {
        Some(Value::String(value)) => Ok(value.clone()),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Err(RecordError::MissingParam {
            action: action.into(),
            param: key,
        }),
    }
}

fn get_optional_string(
    params: &Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<Option<String>, RecordError> {
    match params.get(key) {
        Some(Value::String(value)) => Ok(Some(value.clone())),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Ok(None),
    }
}

fn get_required_number<'a>(
    params: &'a Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<&'a Number, RecordError> {
    match params.get(key) {
        Some(Value::Number(value)) => Ok(value),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Err(RecordError::MissingParam {
            action: action.into(),
            param: key,
        }),
    }
}

fn get_optional_number<'a>(
    params: &'a Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<Option<&'a Number>, RecordError> {
    match params.get(key) {
        Some(Value::Number(value)) => Ok(Some(value)),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Ok(None),
    }
}

fn get_required_bool(
    params: &Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<bool, RecordError> {
    match params.get(key) {
        Some(Value::Bool(value)) => Ok(*value),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Err(RecordError::MissingParam {
            action: action.into(),
            param: key,
        }),
    }
}

fn get_optional_bool(
    params: &Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<Option<bool>, RecordError> {
    match params.get(key) {
        Some(Value::Bool(value)) => Ok(Some(*value)),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Ok(None),
    }
}

fn get_required_string_or_number(
    params: &Map<String, Value>,
    action: &str,
    key: &'static str,
) -> Result<JsArg, RecordError> {
    match params.get(key) {
        Some(Value::String(value)) => Ok(JsArg::String(value.clone())),
        Some(Value::Number(value)) => Ok(JsArg::Number(value.clone())),
        Some(_) => Err(RecordError::InvalidParamType {
            action: action.into(),
            param: key,
        }),
        None => Err(RecordError::MissingParam {
            action: action.into(),
            param: key,
        }),
    }
}

/// Russian follows GOST 7.79-2000 (system B) without its grave accents, which an id cannot have.
/// deunicode writes the letters that are not listed in the same way.
fn transliterate(input: &str) -> String {
    let chars: Vec<char> = input.chars().collect();
    let mut out = String::with_capacity(input.len());
    for (i, &ch) in chars.iter().enumerate() {
        let prev = i.checked_sub(1).map(|prev| chars[prev]);
        let next = chars.get(i + 1).copied();
        let latin = match ch.to_lowercase().next().unwrap_or(ch) {
            'ё' => "yo",
            'ж' => "zh",
            'й' => "j",
            'х' => "x",
            'ц' if next.is_some_and(|next| "еийыЕИЙЫ".contains(next)) => "c",
            'ц' => "cz",
            'ч' => "ch",
            'ш' => "sh",
            'щ' => "shh",
            'ю' => "yu",
            'я' => "ya",
            _ => {
                out.push(ch);
                continue;
            }
        };
        // "Ёлка" -> "Yolka", "ЁЛКА" -> "YOLKA": the next letter tells, the previous one at the
        // end of a word
        let in_capitals = next
            .filter(|next| next.is_alphabetic())
            .or(prev)
            .is_some_and(char::is_uppercase);
        if !ch.is_uppercase() {
            out.push_str(latin);
        } else if in_capitals {
            out.push_str(&latin.to_ascii_uppercase());
        } else {
            out.push_str(&latin[..1].to_ascii_uppercase());
            out.push_str(&latin[1..]);
        }
    }
    deunicode(&out)
}

fn sanitize_identifier(input: &str) -> Option<String> {
    let mut out = String::new();
    let mut prev_underscore = false;
    for ch in input.chars() {
        let mapped = if ch.is_ascii_alphanumeric() || ch == '_' {
            Some(ch)
        } else if ch.is_whitespace() || matches!(ch, '-' | '.' | '/' | '\\') {
            Some('_')
        } else {
            None
        };
        if let Some(mapped) = mapped {
            if mapped == '_' {
                if prev_underscore {
                    continue;
                }
                prev_underscore = true;
            } else {
                prev_underscore = false;
            }
            out.push(mapped);
        }
    }
    out = out.trim_matches('_').to_string();
    if out.is_empty() {
        return None;
    }
    let first = out.chars().next().unwrap();
    if !first.is_ascii_alphabetic() && first != '_' {
        out.insert(0, '_');
    }
    Some(out)
}

fn fallback_base_id(path: &str) -> String {
    let tail = path.rsplit('/').next().unwrap_or(path);
    let tail = sanitize_identifier(&transliterate(tail)).unwrap_or_else(|| "object".to_string());
    format!("obj_{tail}")
}

fn allocate_unique_id(used: &mut BTreeSet<String>, base: &str) -> String {
    if !used.contains(base) {
        let base = base.to_string();
        used.insert(base.clone());
        return base;
    }
    let mut index = 2usize;
    loop {
        let candidate = format!("{}_{}", base, index);
        if !used.contains(&candidate) {
            used.insert(candidate.clone());
            return candidate;
        }
        index += 1;
    }
}

fn clean_description(input: &str) -> Option<String> {
    let mut out = String::new();
    let mut prev_space = false;
    for ch in input.chars() {
        let is_space = ch.is_whitespace() || ch.is_control();
        if is_space {
            if !prev_space && !out.is_empty() {
                out.push(' ');
            }
            prev_space = true;
        } else {
            out.push(ch);
            prev_space = false;
        }
    }
    let trimmed = out.trim().to_string();
    if trimmed.is_empty() {
        None
    } else {
        Some(trimmed)
    }
}

fn sanitize_filename_component(input: &str) -> String {
    let value = transliterate(input);
    let mut out = String::with_capacity(value.len());
    for ch in value.chars() {
        if ch.is_ascii_alphanumeric() || matches!(ch, '_' | '-') {
            out.push(ch);
        } else if ch.is_whitespace() {
            out.push('_');
        }
    }
    if out.is_empty() {
        "value".to_string()
    } else {
        out
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use qtiva_config::TextIndexBehavior;
    use tempfile::tempdir;

    fn make_profile(output_dir: PathBuf, generate_cycles: bool) -> &'static ValidatedRecordProfile {
        Box::leak(Box::new(ValidatedRecordProfile {
            output_dir,
            script_template: "test_{date}_{index:03}.js".to_string(),
            indent_width: 4,
            text_index_behavior: TextIndexBehavior::OnlyIndex,
            generate_cycles,
            cycle_min_count: 3,
            platform_in_launch: true,
        }))
    }

    fn make_options(output_dir: PathBuf, generate_cycles: bool) -> GenerateJsOptions<'static> {
        GenerateJsOptions {
            project_name: "project",
            record_profile_name: "default",
            host_platform: Platform::Linux,
            record_profile: make_profile(output_dir, generate_cycles),
            existing_mappings: Box::leak(Box::new(BTreeMap::new())),
            mapping_paths: Box::leak(Box::new(BTreeMap::from([(
                "app".to_string(),
                PathBuf::from("app.yml"),
            )]))),
        }
    }

    #[test]
    fn comment_spacing_is_preserved() {
        let mut data = RecordData::new();
        data.add_comment("Hello\nWorld", false);
        data.add_comment("Block", true);
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert_eq!(text, "// Hello\n// World\n/*\n * Block\n */\n");
    }

    #[test]
    fn auto_inserts_use_before_action() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "buttonClick",
            "Main/Button",
            r#"{"target_hint":"Login"}"#,
        );
        let dir = tempdir().unwrap();
        let (text, mappings) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains(
            "let main = launch(\"app\", \"linux\");\n\nuse(main);\nbuttonClick(\"Login\");\n"
        ));
        assert_eq!(mappings[Path::new("app.yml")][0].id(), "Login");
    }

    #[test]
    fn app_closed_on_its_own_is_waited_for() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_event(EventType::Launch, "second", "app", "linux");
        data.add_event(EventType::ClosedByApp, "main", "", "");
        data.add_event(EventType::Close, "second", "", "");
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("waitForClose(main);\nclose(second);\n"));
    }

    #[test]
    fn tristate_check_button_renders_check_state() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "checkButton",
            "Main/Tristate",
            r#"{"target_hint":"Tristate","check_state":"PartiallyChecked"}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("checkButton(\"Tristate\", CheckState.PartiallyChecked);\n"));
    }

    #[test]
    fn verification_keeps_value_type() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_verification("main", "Main/Box", "checked", "false");
        data.add_verification("main", "Main/Box", "value", "100");
        data.add_verification("main", "Main/Box", "text", r#""""#);
        data.add_verification("main", "Main/Box", "checkState", r#""Checked""#);
        data.add_verification("main", "Main/Box", "pos", r#"{"x":10,"y":20}"#);
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains(
            "verify(\"obj_Box\", \"checked\", false);\n\
             verify(\"obj_Box\", \"value\", 100);\n\
             verify(\"obj_Box\", \"text\", \"\");\n\
             verify(\"obj_Box\", \"checkState\", \"Checked\");\n\
             verify(\"obj_Box\", \"pos\", {\"x\": 10, \"y\": 20});\n"
        ));
    }

    #[test]
    fn verification_values_render_as_js_literals() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_verification("main", "Main/Box", "color", "null");
        data.add_verification("main", "Main/Box", "ratio", "0.9558255970054029");
        data.add_verification("main", "Main/Box", "list", r#"[1,"a",[true],{"b":null}]"#);
        data.add_verification("main", "Main/Box", "text", r#""a\"b\\c\nd""#);
        data.add_verification("main", "Main/Box", "map", r#"{"__proto__":42,"x":10}"#);
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains(
            "verify(\"obj_Box\", \"color\", null);\n\
             verify(\"obj_Box\", \"ratio\", 0.9558255970054029);\n\
             verify(\"obj_Box\", \"list\", [1, \"a\", [true], {\"b\": null}]);\n\
             verify(\"obj_Box\", \"text\", \"a\\\"b\\\\c\\nd\");\n\
             verify(\"obj_Box\", \"map\", {[\"__proto__\"]: 42, \"x\": 10});\n"
        ));
    }

    #[test]
    fn invalid_verification_value_is_an_error() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_verification("main", "Main/Box", "value", "{bad");
        let dir = tempdir().unwrap();
        let result =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false));
        assert!(matches!(
            result,
            Err(RecordError::InvalidVerificationValue { ref property, .. }) if property == "value"
        ));
    }

    #[test]
    fn launch_without_platform() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_event(EventType::Launch, "debug", "app", "linux-debug");
        let dir = tempdir().unwrap();
        let mut options = make_options(dir.path().to_path_buf(), false);
        let mut profile = options.record_profile.clone();
        profile.platform_in_launch = false;
        options.record_profile = Box::leak(Box::new(profile));
        let (text, _) = render_script_with_mappings(&data, &options).unwrap();
        assert!(text.contains("let main = launch(\"app\");\n"));
        assert!(text.contains("let debug = launch(\"app\", \"debug\");\n"));
    }

    #[test]
    fn enums_render_as_enum_expressions() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "mouseClick",
            "Main/Button",
            r#"{"target_hint":"Login","button":"LeftButton","x":10,"y":20}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("mouseClick(\"Login\", MouseButton.LeftButton, 10, 20);"));
    }

    #[test]
    fn modifiers_render_as_last_argument() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "mouseClick",
            "Main/Canvas",
            r#"{"target_hint":"Canvas","button":"LeftButton","x":10,"y":20,"modifiers":"Ctrl+Shift"}"#,
        );
        data.add_action(
            "main",
            "wheelEvent",
            "Main/Canvas",
            r#"{"target_hint":"Canvas","dx":0,"dy":0,"angleDx":0,"angleDy":-120,"modifiers":"Ctrl"}"#,
        );
        data.add_action(
            "main",
            "buttonClick",
            "Main/Button",
            r#"{"target_hint":"Login","modifiers":"Shift"}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text
            .contains("mouseClick(\"Canvas\", MouseButton.LeftButton, 10, 20, \"Ctrl+Shift\");"));
        assert!(text.contains("wheelEvent(\"Canvas\", 0, 0, 0, -120, \"Ctrl\");"));
        assert!(text.contains("buttonClick(\"Login\", \"Shift\");"));
    }

    #[test]
    fn click_outside_renders_only_a_button_other_than_left() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "clickOutside",
            "Main/Dialog",
            r#"{"target_hint":"Dialog","button":"LeftButton"}"#,
        );
        data.add_action(
            "main",
            "clickOutside",
            "Main/Menu",
            r#"{"target_hint":"Menu","button":"RightButton"}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("clickOutside(\"Dialog\");"));
        assert!(text.contains("clickOutside(\"Menu\", MouseButton.RightButton);"));
    }

    #[test]
    fn holds_render_the_hold_as_last_argument() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "buttonHold",
            "Main/Button",
            r#"{"target_hint":"Login","hold_ms":1000,"modifiers":"Shift"}"#,
        );
        data.add_action("main", "mouseAreaHold", "Main/Area", r#"{"hold_ms":900}"#);
        data.add_action(
            "main",
            "mouseHold",
            "Main/Canvas",
            r#"{"target_hint":"Canvas","button":"LeftButton","x":10,"y":20,"hold_ms":1200}"#,
        );
        data.add_action(
            "main",
            "touchHold",
            "Main/Canvas",
            r#"{"target_hint":"Canvas","x":30,"y":40,"hold_ms":800}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("buttonHold(\"Login\", 1000);"));
        assert!(text.contains(", 900);"));
        assert!(text.contains("mouseHold(\"Canvas\", MouseButton.LeftButton, 10, 20, 1200);"));
        assert!(text.contains("touchHold(\"Canvas\", 30, 40, 800);"));
    }

    #[test]
    fn view_positions_render_as_numbers() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "delegateClick",
            "Main/List",
            r#"{"target_hint":"List","indexPath":5,"text":"Apple"}"#,
        );
        data.add_action(
            "main",
            "delegateDblClick",
            "Main/Table",
            r#"{"target_hint":"Table","indexPath":[2,3]}"#,
        );
        data.add_action(
            "main",
            "delegateClick",
            "Main/Tree",
            r#"{"target_hint":"Tree","indexPath":[0,1],"column":1,"text":"Leaf"}"#,
        );
        data.add_action(
            "main",
            "expandDelegate",
            "Main/Tree",
            r#"{"target_hint":"Tree","indexPath":[0]}"#,
        );
        data.add_action(
            "main",
            "setText",
            "Main/Tree",
            r#"{"target_hint":"Tree","text":"New","indexPath":[0,1],"column":2}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("delegateClick(\"List\", 5);"));
        assert!(text.contains("delegateDblClick(\"Table\", [2, 3]);"));
        assert!(text.contains("delegateClick(\"Tree\", [0, 1], 1);"));
        assert!(text.contains("expandDelegate(\"Tree\", [0]);"));
        assert!(text.contains("setText(\"Tree\", \"New\", [0, 1], 2);"));
    }

    #[test]
    fn key_in_cell_editor_renders_with_position() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "keyEvent",
            "Main/Table",
            r#"{"target_hint":"Table","key":"Return","indexPath":[2,3]}"#,
        );
        data.add_action(
            "main",
            "keyEvent",
            "Main/Tree",
            r#"{"target_hint":"Tree","key":"Esc","indexPath":[0,1],"column":2}"#,
        );
        data.add_action(
            "main",
            "keyEvent",
            "Main/Name",
            r#"{"target_hint":"Name","key":"Tab"}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains("keyEvent(\"Table\", \"Return\", [2, 3]);"));
        assert!(text.contains("keyEvent(\"Tree\", \"Esc\", [0, 1], 2);"));
        assert!(text.contains("keyEvent(\"Name\", \"Tab\");"));
    }

    #[test]
    fn selection_renders_as_ranges() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "setSelection",
            "Main/Table",
            r#"{"target_hint":"Table","cells":[{"rows":[1,5],"columns":"ALL"},{"rows":7,"columns":[0,2]}],"indexPath":[7,2]}"#,
        );
        data.add_action(
            "main",
            "setSelection",
            "Main/Tree",
            r#"{"target_hint":"Tree","cells":[{"parent":[0,2],"rows":1,"columns":"ALL"}],"indexPath":[0,2,1],"column":1}"#,
        );
        data.add_action(
            "main",
            "setSelection",
            "Main/List",
            r#"{"target_hint":"List","cells":[{"rows":"ALL"}]}"#,
        );
        data.add_action(
            "main",
            "clearSelection",
            "Main/List",
            r#"{"target_hint":"List"}"#,
        );
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), false))
                .unwrap();
        assert!(text.contains(
            "setSelection(\"Table\", [{rows: [1, 5], columns: \"ALL\"}, {rows: 7, columns: [0, 2]}], [7, 2]);"
        ));
        assert!(text.contains(
            "setSelection(\"Tree\", [{parent: [0, 2], rows: 1, columns: \"ALL\"}], [0, 2, 1], 1);"
        ));
        assert!(text.contains("setSelection(\"List\", [{rows: \"ALL\"}]);"));
        assert!(text.contains("clearSelection(\"List\");"));
    }

    #[test]
    fn tree_column_follows_position_after_text() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "delegateClick",
            "Main/Tree",
            r#"{"target_hint":"Tree","indexPath":[0,1],"column":1,"text":"Leaf"}"#,
        );
        let dir = tempdir().unwrap();
        let mut options = make_options(dir.path().to_path_buf(), false);
        let profile = Box::leak(Box::new(options.record_profile.clone()));
        profile.text_index_behavior = TextIndexBehavior::TextIndex;
        options.record_profile = profile;
        let (text, _) = render_script_with_mappings(&data, &options).unwrap();
        assert!(text.contains("delegateClick(\"Tree\", \"Leaf\", [0, 1], 1);"));

        // Text alone stands for the cell, the column goes with the position
        let profile = Box::leak(Box::new(options.record_profile.clone()));
        profile.text_index_behavior = TextIndexBehavior::OnlyText;
        options.record_profile = profile;
        let (text, _) = render_script_with_mappings(&data, &options).unwrap();
        assert!(text.contains("delegateClick(\"Tree\", \"Leaf\");"));
    }

    #[test]
    fn undo_command_keeps_row_with_text() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        data.add_action(
            "main",
            "undoCommand",
            "Main/Undo",
            r#"{"target_hint":"Undo","index":3,"text":"Add item"}"#,
        );
        let dir = tempdir().unwrap();
        let mut options = make_options(dir.path().to_path_buf(), false);
        let (text, _) = render_script_with_mappings(&data, &options).unwrap();
        assert!(text.contains("undoCommand(\"Undo\", 3);"));

        let profile = Box::leak(Box::new(options.record_profile.clone()));
        profile.text_index_behavior = TextIndexBehavior::OnlyText;
        options.record_profile = profile;
        let (text, _) = render_script_with_mappings(&data, &options).unwrap();
        assert!(text.contains("undoCommand(\"Undo\", \"Add item\", 3);"));
    }

    #[test]
    fn repeated_actions_can_be_compacted_to_loop() {
        let mut data = RecordData::new();
        data.add_event(EventType::Launch, "main", "app", "linux");
        for _ in 0..3 {
            data.add_action(
                "main",
                "buttonClick",
                "Main/Button",
                r#"{"target_hint":"Login"}"#,
            );
        }
        let dir = tempdir().unwrap();
        let (text, _) =
            render_script_with_mappings(&data, &make_options(dir.path().to_path_buf(), true))
                .unwrap();
        assert!(text.contains("for (let i = 0; i < 3; ++i) {"));
    }

    #[test]
    fn long_ids_are_cut() {
        let mut state = MappingState::new(&[]);
        let hint = "Я".repeat(100);
        assert_eq!(state.resolve_id("a", Some(&hint)), "YA".repeat(32));
        assert_eq!(
            state.resolve_id("b", Some(&hint)),
            format!("{}_2", "YA".repeat(32))
        );
        assert_eq!(state.resolve_id(&"c".repeat(200), None).len(), 64);
    }

    #[test]
    fn script_index_grows_past_its_width() {
        let dir = tempdir().unwrap();
        let next = || allocate_script_path(dir.path(), "t_{index:03}.js", "t_{index:03}.js");
        assert_eq!(next().unwrap(), dir.path().join("t_001.js"));
        fs::write(dir.path().join("t_999.js"), "").unwrap();
        assert_eq!(next().unwrap(), dir.path().join("t_1000.js"));
        fs::write(dir.path().join("t_1000.js"), "").unwrap();
        assert_eq!(next().unwrap(), dir.path().join("t_1001.js"));
    }

    #[test]
    fn russian_ids_follow_gost() {
        for (text, id) in [
            (
                "абвгдеёжзийклмнопрстуфхцчшщъыьэюя",
                "abvgdeyozhzijklmnoprstufxczchshshhyeyuya",
            ),
            (
                "АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ",
                "ABVGDEYOZHZIJKLMNOPRSTUFXCZCHSHSHHYEYUYA",
            ),
            ("ЁЛКА", "YOLKA"),
            ("Ёлка", "Yolka"),
            ("МОЁ", "MOYO"),
            ("Я и ТЫ", "Ya_i_TY"),
            ("Открыть файл…", "Otkryt_fajl"),
            ("Функция", "Funkciya"),
            ("Цвет", "Czvet"),
            ("ЦЕХ", "CEX"),
            ("Маршрут № 5", "Marshrut_No_5"),
        ] {
            assert_eq!(
                sanitize_identifier(&transliterate(text)).as_deref(),
                Some(id)
            );
        }
    }
}
