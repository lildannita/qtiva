use strum::AsRefStr;

#[derive(Debug, Clone, Copy, PartialEq, Eq, AsRefStr)]
pub enum EventType {
    #[strum(serialize = "launch")]
    Launch,
    #[strum(serialize = "close")]
    Close,
    #[strum(serialize = "closed_by_app")]
    ClosedByApp,
}

#[derive(Debug)]
pub(crate) enum RecordEntry {
    Action(RecordedAction),
    Verification(RecordedVerification),
    Comment(RecordedComment),
    ScriptEvent(RecordedEvent),
}

#[derive(Debug)]
pub(crate) struct RecordedAction {
    pub instance_id: String,
    pub action: String,
    pub target_path: String,
    pub json_params: String,
}

#[derive(Debug)]
pub(crate) struct RecordedVerification {
    pub instance_id: String,
    pub target_path: String,
    pub property: String,
    /// The expected value as JSON: its type is kept in the script
    pub value: String,
}

#[derive(Debug)]
pub(crate) struct RecordedComment {
    pub text: String,
    pub is_block: bool,
}

#[derive(Debug)]
pub(crate) struct RecordedEvent {
    pub event_type: EventType,
    pub instance_id: String,
    pub app_id: String,
    pub profile_key: String,
}

#[derive(Debug)]
pub struct RecordData {
    entries: Vec<RecordEntry>,
}

impl RecordData {
    pub fn new() -> Self {
        Self {
            entries: Vec::new(),
        }
    }

    pub fn add_action(
        &mut self,
        instance_id: &str,
        action: &str,
        target_path: &str,
        json_params: &str,
    ) {
        self.entries.push(RecordEntry::Action(RecordedAction {
            instance_id: instance_id.into(),
            action: action.into(),
            target_path: target_path.into(),
            json_params: json_params.into(),
        }));
    }

    pub fn add_comment(&mut self, text: &str, is_block: bool) {
        self.entries.push(RecordEntry::Comment(RecordedComment {
            text: text.into(),
            is_block,
        }));
    }

    pub fn add_verification(
        &mut self,
        instance_id: &str,
        target_path: &str,
        property: &str,
        value: &str,
    ) {
        self.entries
            .push(RecordEntry::Verification(RecordedVerification {
                instance_id: instance_id.into(),
                target_path: target_path.into(),
                property: property.into(),
                value: value.into(),
            }));
    }

    pub fn add_event(
        &mut self,
        event_type: EventType,
        instance_id: &str,
        app_id: &str,
        profile_key: &str,
    ) {
        self.entries.push(RecordEntry::ScriptEvent(RecordedEvent {
            event_type,
            instance_id: instance_id.into(),
            app_id: app_id.into(),
            profile_key: profile_key.into(),
        }));
    }

    #[inline]
    pub(crate) fn entries(&self) -> &[RecordEntry] {
        &self.entries
    }
}
