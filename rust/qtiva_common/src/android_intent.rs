use strum::AsRefStr;

/// Type of an Android intent extra, corresponding to `am start` flags.
#[derive(Debug, Clone, Copy, PartialEq, Eq, AsRefStr)]
pub enum IntentExtraType {
    /// `--es` (Extra String)
    #[strum(serialize = "es")]
    String,
    /// `--ez` (Extra Boolean)
    #[strum(serialize = "ez")]
    Bool,
    /// `--el` (Extra Long, i64)
    #[strum(serialize = "el")]
    Long,
    /// `--ei` (Extra Integer, i32)
    #[strum(serialize = "ei")]
    Int,
    /// `--ef` (Extra Float, f32)
    #[strum(serialize = "ef")]
    Float,
    /// `--eu` (Extra URI)
    #[strum(serialize = "eu")]
    Uri,
    /// `--esa` (Extra String Array)
    #[strum(serialize = "esa")]
    StringArray,
    /// `--eia` (Extra Int Array)
    #[strum(serialize = "eia")]
    IntArray,
    /// `--ela` (Extra Long Array)
    #[strum(serialize = "ela")]
    LongArray,
}

impl IntentExtraType {
    /// Human-readable type name for error messages.
    pub fn type_name(&self) -> &'static str {
        match self {
            Self::String => "string",
            Self::Bool => "bool",
            Self::Long => "long (i64)",
            Self::Int => "int (i32)",
            Self::Float => "float",
            Self::Uri => "URI string",
            Self::StringArray => "string array",
            Self::IntArray => "int array",
            Self::LongArray => "long array",
        }
    }

    /// Parse a YAML key prefix to determine the intent extra type.
    pub fn from_key(key: &str) -> Option<(Self, &str)> {
        // Try 3-char prefixes first to avoid ambiguity with 2-char prefixes
        for typ in [Self::StringArray, Self::IntArray, Self::LongArray] {
            let full_prefix = format!("{}_", typ.as_ref());
            if let Some(name) = key.strip_prefix(&full_prefix) {
                return Some((typ, name));
            }
        }
        for typ in [
            Self::String,
            Self::Bool,
            Self::Long,
            Self::Int,
            Self::Float,
            Self::Uri,
        ] {
            let full_prefix = format!("{}_", typ.as_ref());
            if let Some(name) = key.strip_prefix(&full_prefix) {
                return Some((typ, name));
            }
        }
        None
    }
}

/// Validated value of an Android intent extra.
///
/// Float is stored as a validated string to preserve `Eq`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum IntentExtraValue {
    String(String),
    Bool(bool),
    Long(i64),
    Int(i32),
    /// Validated f32, stored as string representation for Eq compatibility.
    Float(String),
    Uri(String),
    StringArray(Vec<String>),
    IntArray(Vec<i32>),
    LongArray(Vec<i64>),
}

impl IntentExtraValue {
    /// Format the value for use in `am start` command.
    pub fn am_value(&self) -> String {
        match self {
            Self::String(s) | Self::Uri(s) | Self::Float(s) => s.clone(),
            Self::Bool(b) => b.to_string(),
            Self::Long(l) => l.to_string(),
            Self::Int(i) => i.to_string(),
            Self::StringArray(arr) => arr.join(","),
            Self::IntArray(arr) => arr
                .iter()
                .map(|i| i.to_string())
                .collect::<Vec<_>>()
                .join(","),
            Self::LongArray(arr) => arr
                .iter()
                .map(|l| l.to_string())
                .collect::<Vec<_>>()
                .join(","),
        }
    }
}

/// A single validated Android intent extra.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct IntentExtra {
    extra_type: IntentExtraType,
    name: String,
    value: IntentExtraValue,
}

impl IntentExtra {
    pub fn new(extra_type: IntentExtraType, name: String, value: IntentExtraValue) -> Self {
        Self {
            extra_type,
            name,
            value,
        }
    }

    #[inline]
    pub fn extra_type(&self) -> &IntentExtraType {
        &self.extra_type
    }

    #[inline]
    pub fn name(&self) -> &str {
        &self.name
    }

    #[inline]
    pub fn value(&self) -> &IntentExtraValue {
        &self.value
    }

    /// The `am start` flag (e.g. `"--es"`, `"--ez"`).
    #[inline]
    pub fn am_flag(&self) -> String {
        format!("--{}", self.extra_type.as_ref())
    }

    /// The value formatted for `am start`.
    #[inline]
    pub fn am_value(&self) -> String {
        self.value.am_value()
    }
}
