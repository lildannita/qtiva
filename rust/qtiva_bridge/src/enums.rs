pub enum CoreLaunchMode {
    Record,
    Playback,
}

impl From<&qtiva_common::LaunchMode> for CoreLaunchMode {
    fn from(value: &qtiva_common::LaunchMode) -> Self {
        use qtiva_common::LaunchMode;
        match value {
            LaunchMode::Record(_) => CoreLaunchMode::Record,
            LaunchMode::Playback(_) => CoreLaunchMode::Playback,
        }
    }
}
