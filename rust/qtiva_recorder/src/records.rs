use log::debug;

enum RecordEntry {
    Action(RecordedAction),
    Verification(RecordedVerification),
    Comment(RecordedComment),
    ScriptEvent(RecordedEvent),
}

struct RecordedAction {
    pub instance_id: String,
    pub action: String,
    pub target_path: String,
    pub json_params: String,
}

struct RecordedVerification {
    pub instance_id: String,
    pub target_path: String,
    pub json_properties: String,
}

struct RecordedComment {
    pub text: String,
    pub is_block: bool,
}

struct RecordedEvent {
    pub event_type: String,
    pub instance_id: String,
    pub app_id: String,
    pub profile_key: String,
}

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
        debug!("new comment:\ntext = \"{text}\"\nis_block = {is_block}");
    }

    pub fn add_verification(
        &mut self,
        instance_id: &str,
        target_path: &str,
        json_properties: &str,
    ) {
        self.entries
            .push(RecordEntry::Verification(RecordedVerification {
                instance_id: instance_id.into(),
                target_path: target_path.into(),
                json_properties: json_properties.into(),
            }));
    }

    pub fn add_event(
        &mut self,
        event_type: &str,
        instance_id: &str,
        app_id: &str,
        profile_key: &str,
    ) {
        self.entries.push(RecordEntry::ScriptEvent(RecordedEvent {
            event_type: event_type.into(),
            instance_id: instance_id.into(),
            app_id: app_id.into(),
            profile_key: profile_key.into(),
        }));
    }
}
