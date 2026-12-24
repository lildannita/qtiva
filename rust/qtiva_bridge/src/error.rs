#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CoreErrorType {
    Unknown,
    // Config:
    ConfigEmptyPath,
    ConfigEmptyVar,
    ConfigUnclosedVar,
    ConfigUnknownQtivaVar,
    ConfigQtivaVarNotAllowed,
    ConfigNoParentDir,
    ConfigDotenv,
    ConfigIo,
    ConfigYaml,
    ConfigMissingField,
    ConfigInvalidFieldValue,
    ConfigInvalidDuration,
    ConfigMissingAppField,
    ConfigNoProfiles,
    ConfigUnknownProfilePlatform,
    ConfigEmptyProfileSuffix,
    ConfigUnresolvedVar,
    ConfigMissingProfileField,
    ConfigCopyOfNotFound,
    ConfigCopyOfCircularChain,
    ConfigInvalidProfileFields,
    ConfigReservedEnvKey,
    ConfigInvalidIntentExtraKey,
    ConfigIntentExtraTypeMismatch,
    ConfigReservedIntentExtraName,
    ConfigInvalidSectionProfileName,
    ConfigEmptySectionProfileSuffix,
    ConfigMissingSectionProfileRequiredField,
    ConfigSectionCopyOfNotFound,
    ConfigSectionCopyOfCircularChain,
    // Mapping:
    MappingEmptyPath,
    MappingIo,
    MappingYaml,
    MappingMissingField,
    MappingInvalidId,
    MappingEmptyEntryPath,
    MappingEmptyPathSegment,
    MappingDuplicateId,
    MappingNotASequence,
    // Pack:
    PackNoPacksDir,
    PackPacksDirEnvInvalid,
    PackNoPacksFound,
    PackPacksDirReadFailed,
    PackManifestReadFailed,
    PackManifestParseFailed,
    // Platform:
    PlatformEmptyPath,
    PlatformBinaryNotFound,
    PlatformIo,
    PlatformParseFailed,
    PlatformUnsupportedFormat,
    PlatformUnknownElfArch,
    PlatformUnknownMachOArch,
    PlatformUnknownPeArch,
    PlatformNoQtDependency,
    PlatformQtLibDirNotFound,
    PlatformNoMatchingPack,
    PlatformAgentNotFound,
    PlatformQtDepsNotFound,
    PlatformLaunchNotSupported,
    PlatformMissingAgentDeps,
    // Apk:
    ApkEmptyPath,
    ApkApkNotFound,
    ApkIo,
    ApkZipError,
    ApkNoNativeLibs,
    ApkElfParseFailed,
    ApkNoQtDependency,
    ApkQtMinorNotDetected,
    ApkNoAppLib,
    ApkMultipleAbis,
    ApkAbiNotFound,
    ApkMissingTools,
    ApkAndroidSdkNotFound,
    ApkNoBuildTools,
    ApkDebugKeystoreNotFound,
    ApkCommandFailed,
    ApkTempDirFailed,
    ApkNoMatchingPack,
    ApkMissingAgentDeps,
    ApkNoDevices,
    ApkMultipleDevices,
    ApkAlreadyRunning,
    ApkAdbFailed,
    ApkBadgingParseFailed,
    ApkAdbPortExhausted,
    // Record:
    RecordOutputDirIo,
    RecordOutputDirScan,
    RecordScriptWrite,
    RecordUnexpected,
    // Session:
    SessionNoParentDir,
    SessionProfileNotFound,
    SessionScriptNotFound,
    SessionDirCreation,
    SessionIsNotDir,
    SessionFileWrite,
    SessionAppNotFound,
    SessionProfileResolveError,
    SessionRunCountOverflow,
    SessionUsage,
    SessionConflictingModes,
    SessionNoConfigPath,
    SessionNoMode,
    SessionUnknownArgument,
    SessionScriptsInRecord,
}

#[derive(Debug, Clone)]
pub struct CoreError {
    err_type: CoreErrorType,
    abbr: &'static str,
    params: Vec<String>,
    message: String,
}

impl Default for CoreError {
    fn default() -> Self {
        Self {
            err_type: CoreErrorType::Unknown,
            abbr: "UNKNOWN",
            params: Vec::default(),
            message: "Unknown error".into(),
        }
    }
}

impl CoreError {
    #[inline]
    pub fn new(
        err_type: CoreErrorType,
        abbr: &'static str,
        params: Vec<String>,
        message: String,
    ) -> Self {
        Self {
            err_type,
            abbr,
            params,
            message,
        }
    }
    #[inline]
    pub fn err_type(&self) -> CoreErrorType {
        self.err_type
    }
    #[inline]
    pub fn abbr(&self) -> &str {
        &self.abbr
    }
    #[inline]
    pub fn params(&self) -> &[String] {
        &self.params
    }
    #[inline]
    pub fn message(&self) -> &str {
        &self.message
    }
    #[inline]
    pub fn to_string(&self) -> String {
        format!("[{}] {}", self.abbr, self.message)
    }
}

impl From<qtiva_config::ConfigError> for CoreError {
    fn from(error: qtiva_config::ConfigError) -> Self {
        use qtiva_config::ConfigError;
        let message = error.to_string();
        let (err_type, abbr, params) = match &error {
            ConfigError::EmptyPath => (CoreErrorType::ConfigEmptyPath, "CFG_EMP_PATH", vec![]),
            ConfigError::EmptyVar => (CoreErrorType::ConfigEmptyVar, "CFG_EMP_VAR", vec![]),
            ConfigError::UnclosedVar(f) => (
                CoreErrorType::ConfigUnclosedVar,
                "CFG_UNC_VAR",
                vec![f.clone()],
            ),
            ConfigError::UnknownQtivaVar(f) => (
                CoreErrorType::ConfigUnknownQtivaVar,
                "CFG_UNK_QVAR",
                vec![f.clone()],
            ),
            ConfigError::QtivaVarNotAllowed(f) => (
                CoreErrorType::ConfigQtivaVarNotAllowed,
                "CFG_QVAR_PLACE",
                vec![f.clone()],
            ),
            ConfigError::NoParentDir(f) => (
                CoreErrorType::ConfigNoParentDir,
                "CFG_NO_PDIR",
                vec![f.clone()],
            ),
            ConfigError::Dotenv(e) => (CoreErrorType::ConfigDotenv, "CFG_DOT", vec![e.to_string()]),
            ConfigError::Io(e) => (CoreErrorType::ConfigIo, "CFG_IO", vec![e.to_string()]),
            ConfigError::Yaml(e) => (CoreErrorType::ConfigYaml, "CFG_YAML", vec![e.to_string()]),
            ConfigError::MissingField(f) => (
                CoreErrorType::ConfigMissingField,
                "CFG_MISS_FLD",
                vec![f.clone()],
            ),
            ConfigError::InvalidFieldValue {
                field,
                value,
                expected,
            } => (
                CoreErrorType::ConfigInvalidFieldValue,
                "CFG_INV_FLD",
                vec![field.clone(), value.clone(), expected.clone()],
            ),
            ConfigError::InvalidDuration { value, reason } => (
                CoreErrorType::ConfigInvalidDuration,
                "CFG_INV_DUR",
                vec![value.clone(), reason.to_string()],
            ),
            ConfigError::MissingAppField { app_id, field } => (
                CoreErrorType::ConfigMissingAppField,
                "CFG_MISS_APP",
                vec![app_id.clone(), field.to_string()],
            ),
            ConfigError::NoProfiles(f) => (
                CoreErrorType::ConfigNoProfiles,
                "CFG_NO_PROF",
                vec![f.clone()],
            ),
            ConfigError::UnknownProfilePlatform { app_id, profile } => (
                CoreErrorType::ConfigUnknownProfilePlatform,
                "CFG_UNK_PROF",
                vec![app_id.clone(), profile.clone()],
            ),
            ConfigError::EmptyProfileSuffix { app_id, profile } => (
                CoreErrorType::ConfigEmptyProfileSuffix,
                "CFG_EMP_SFX",
                vec![app_id.clone(), profile.clone()],
            ),
            ConfigError::UnresolvedVar {
                app_id,
                profile,
                var_name,
            } => (
                CoreErrorType::ConfigUnresolvedVar,
                "CFG_UNRES_VAR",
                vec![app_id.clone(), profile.clone(), var_name.clone()],
            ),
            ConfigError::MissingProfileField {
                app_id,
                profile,
                field,
            } => (
                CoreErrorType::ConfigMissingProfileField,
                "CFG_MISS_PFLD",
                vec![app_id.clone(), profile.clone(), field.to_string()],
            ),
            ConfigError::CopyOfNotFound { app_id, parent_id } => (
                CoreErrorType::ConfigCopyOfNotFound,
                "CFG_NO_COPY",
                vec![app_id.clone(), parent_id.clone()],
            ),
            ConfigError::CopyOfCircularChain { app_id, chain } => (
                CoreErrorType::ConfigCopyOfCircularChain,
                "CFG_CIRC_COPY",
                vec![app_id.clone(), chain.clone()],
            ),
            ConfigError::InvalidProfileFields {
                app_id,
                profile,
                platform,
                fields,
            } => (
                CoreErrorType::ConfigInvalidProfileFields,
                "CFG_INV_PFLD",
                vec![
                    app_id.clone(),
                    profile.clone(),
                    platform.clone(),
                    fields.clone(),
                ],
            ),
            ConfigError::ReservedEnvKey { key, context } => (
                CoreErrorType::ConfigReservedEnvKey,
                "CFG_RES_ENV",
                vec![key.clone(), context.clone()],
            ),
            ConfigError::InvalidIntentExtraKey {
                app_id,
                profile,
                key,
            } => (
                CoreErrorType::ConfigInvalidIntentExtraKey,
                "CFG_INV_IKEY",
                vec![app_id.clone(), profile.clone(), key.clone()],
            ),
            ConfigError::IntentExtraTypeMismatch {
                app_id,
                profile,
                key,
                expected,
                actual,
            } => (
                CoreErrorType::ConfigIntentExtraTypeMismatch,
                "CFG_IEX_TYPE",
                vec![
                    app_id.clone(),
                    profile.clone(),
                    key.clone(),
                    expected.clone(),
                    actual.clone(),
                ],
            ),
            ConfigError::ReservedIntentExtraName {
                app_id,
                profile,
                name,
            } => (
                CoreErrorType::ConfigReservedIntentExtraName,
                "CFG_RES_INAME",
                vec![app_id.clone(), profile.clone(), name.clone()],
            ),
            ConfigError::InvalidSectionProfileName {
                section,
                profile,
                prefix,
            } => (
                CoreErrorType::ConfigInvalidSectionProfileName,
                "CFG_INV_SPN",
                vec![section.clone(), profile.clone(), prefix.clone()],
            ),
            ConfigError::EmptySectionProfileSuffix {
                section,
                profile,
                prefix,
            } => (
                CoreErrorType::ConfigEmptySectionProfileSuffix,
                "CFG_EMP_SSFX",
                vec![section.clone(), profile.clone(), prefix.clone()],
            ),
            ConfigError::MissingSectionProfileRequiredField {
                section,
                profile,
                field,
            } => (
                CoreErrorType::ConfigMissingSectionProfileRequiredField,
                "CFG_MISS_SRFLD",
                vec![section.clone(), profile.clone(), field.clone()],
            ),
            ConfigError::SectionCopyOfNotFound {
                section,
                profile,
                parent,
            } => (
                CoreErrorType::ConfigSectionCopyOfNotFound,
                "CFG_NO_SCOPY",
                vec![section.clone(), profile.clone(), parent.clone()],
            ),
            ConfigError::SectionCopyOfCircularChain {
                section,
                profile,
                chain,
            } => (
                CoreErrorType::ConfigSectionCopyOfCircularChain,
                "CFG_CIRC_SCOPY",
                vec![section.clone(), profile.clone(), chain.clone()],
            ),
        };
        CoreError {
            err_type,
            abbr,
            params,
            message,
        }
    }
}

impl From<qtiva_mapping::MappingError> for CoreError {
    fn from(error: qtiva_mapping::MappingError) -> Self {
        use qtiva_mapping::MappingError;
        let message = error.to_string();
        let (err_type, abbr, params) = match &error {
            MappingError::EmptyPath => (CoreErrorType::MappingEmptyPath, "MAP_EMP_PATH", vec![]),
            MappingError::Io { path, source } => (
                CoreErrorType::MappingIo,
                "MAP_IO",
                vec![path.clone(), source.to_string()],
            ),
            MappingError::Yaml { path, source } => (
                CoreErrorType::MappingYaml,
                "MAP_YAML",
                vec![path.clone(), source.to_string()],
            ),
            MappingError::MissingField { path, index, field } => (
                CoreErrorType::MappingMissingField,
                "MAP_MISS_FLD",
                vec![path.clone(), index.to_string(), field.to_string()],
            ),
            MappingError::InvalidId { path, index, id } => (
                CoreErrorType::MappingInvalidId,
                "MAP_INV_ID",
                vec![path.clone(), index.to_string(), id.clone()],
            ),
            MappingError::EmptyEntryPath { path, index } => (
                CoreErrorType::MappingEmptyEntryPath,
                "MAP_EMP_EPATH",
                vec![path.clone(), index.to_string()],
            ),
            MappingError::EmptyPathSegment {
                path,
                index,
                entry_path,
            } => (
                CoreErrorType::MappingEmptyPathSegment,
                "MAP_EMP_SEG",
                vec![path.clone(), index.to_string(), entry_path.clone()],
            ),
            MappingError::DuplicateId {
                path,
                id,
                first,
                duplicate,
            } => (
                CoreErrorType::MappingDuplicateId,
                "MAP_DUP_ID",
                vec![
                    path.clone(),
                    id.clone(),
                    first.to_string(),
                    duplicate.to_string(),
                ],
            ),
            MappingError::NotASequence { path } => (
                CoreErrorType::MappingNotASequence,
                "MAP_NO_SEQ",
                vec![path.clone()],
            ),
        };
        CoreError {
            err_type,
            abbr,
            params,
            message,
        }
    }
}

impl From<qtiva_pack::PackError> for CoreError {
    fn from(error: qtiva_pack::PackError) -> Self {
        use qtiva_pack::PackError;
        let message = error.to_string();
        let (err_type, abbr, params) = match &error {
            PackError::NoPacksDir => (CoreErrorType::PackNoPacksDir, "PK_NO_DIR", vec![]),
            PackError::PacksDirEnvInvalid { path } => (
                CoreErrorType::PackPacksDirEnvInvalid,
                "PK_DIR_ENV",
                vec![path.to_string_lossy().to_string()],
            ),
            PackError::NoPacksFound(dirs) => (
                CoreErrorType::PackNoPacksFound,
                "PK_NO_FOUND",
                vec![dirs.clone()],
            ),
            PackError::PacksDirReadFailed { path, source } => (
                CoreErrorType::PackPacksDirReadFailed,
                "PK_DIR_RD",
                vec![path.to_string_lossy().to_string(), source.to_string()],
            ),
            PackError::ManifestReadFailed { path, source } => (
                CoreErrorType::PackManifestReadFailed,
                "PK_MAN_RD",
                vec![path.to_string_lossy().to_string(), source.to_string()],
            ),
            PackError::ManifestParseFailed { path, source } => (
                CoreErrorType::PackManifestParseFailed,
                "PK_MAN_PARSE",
                vec![path.to_string_lossy().to_string(), source.to_string()],
            ),
        };
        CoreError {
            err_type,
            abbr,
            params,
            message,
        }
    }
}

impl From<qtiva_platform::PlatformError> for CoreError {
    fn from(error: qtiva_platform::PlatformError) -> Self {
        use qtiva_platform::PlatformError;

        let message = error.to_string();
        let (err_type, abbr, params) = match &error {
            PlatformError::EmptyPath => (CoreErrorType::PlatformEmptyPath, "PLT_EMP_PATH", vec![]),
            PlatformError::BinaryNotFound(path) => (
                CoreErrorType::PlatformBinaryNotFound,
                "PLT_NO_BIN",
                vec![path.to_string_lossy().to_string()],
            ),
            PlatformError::Io { path, source } => (
                CoreErrorType::PlatformIo,
                "PLT_IO",
                vec![path.to_string_lossy().to_string(), source.to_string()],
            ),
            PlatformError::ParseFailed { path, reason } => (
                CoreErrorType::PlatformParseFailed,
                "PLT_PARSE",
                vec![path.to_string_lossy().to_string(), reason.clone()],
            ),
            PlatformError::UnsupportedFormat(path) => (
                CoreErrorType::PlatformUnsupportedFormat,
                "PLT_UNSUP_FMT",
                vec![path.to_string_lossy().to_string()],
            ),
            PlatformError::UnknownElfArch(machine) => (
                CoreErrorType::PlatformUnknownElfArch,
                "PLT_ELF_ARCH",
                vec![machine.to_string()],
            ),
            PlatformError::UnknownMachOArch(cputype) => (
                CoreErrorType::PlatformUnknownMachOArch,
                "PLT_MACH_ARCH",
                vec![cputype.to_string()],
            ),
            PlatformError::UnknownPeArch(cputype) => (
                CoreErrorType::PlatformUnknownPeArch,
                "PLT_PE_ARCH",
                vec![cputype.to_string()],
            ),
            PlatformError::NoQtDependency(path) => (
                CoreErrorType::PlatformNoQtDependency,
                "PLT_NO_QTDEP",
                vec![path.to_string_lossy().to_string()],
            ),
            PlatformError::QtLibDirNotFound(path) => (
                CoreErrorType::PlatformQtLibDirNotFound,
                "PLT_NO_QTLIB",
                vec![path.to_string_lossy().to_string()],
            ),
            PlatformError::NoMatchingPack {
                platform,
                arch,
                qt_major,
                qt_minor,
                searched_dir,
            } => (
                CoreErrorType::PlatformNoMatchingPack,
                "PLT_NO_PACK",
                vec![
                    platform.clone(),
                    arch.clone(),
                    qt_major.to_string(),
                    qt_minor.to_string(),
                    searched_dir.to_string_lossy().to_string(),
                ],
            ),
            PlatformError::AgentNotFound(path) => (
                CoreErrorType::PlatformAgentNotFound,
                "PLT_NO_AGENT",
                vec![path.to_string_lossy().to_string()],
            ),
            PlatformError::QtDepsNotFound(path) => (
                CoreErrorType::PlatformQtDepsNotFound,
                "PLT_NO_QTDEPS",
                vec![path.to_string_lossy().to_string()],
            ),
            PlatformError::LaunchNotSupported(platform) => (
                CoreErrorType::PlatformLaunchNotSupported,
                "PLT_NO_LAUNCH",
                vec![platform.clone()],
            ),
            PlatformError::MissingAgentDeps { libs } => (
                CoreErrorType::PlatformMissingAgentDeps,
                "PLT_MISS_DEPS",
                libs.clone(),
            ),
        };
        CoreError {
            err_type,
            abbr,
            params,
            message,
        }
    }
}

impl From<qtiva_apk::ApkError> for CoreError {
    fn from(error: qtiva_apk::ApkError) -> Self {
        use qtiva_apk::ApkError;
        let message = error.to_string();
        let (err_type, abbr, params) = match &error {
            ApkError::EmptyPath => (CoreErrorType::ApkEmptyPath, "APK_EMP_PATH", vec![]),
            ApkError::ApkNotFound(path) => (
                CoreErrorType::ApkApkNotFound,
                "APK_NO_FILE",
                vec![path.display().to_string()],
            ),
            ApkError::Io { path, source } => (
                CoreErrorType::ApkIo,
                "APK_IO",
                vec![path.display().to_string(), source.to_string()],
            ),
            ApkError::ZipError { path, source } => (
                CoreErrorType::ApkZipError,
                "APK_ZIP",
                vec![path.display().to_string(), source.to_string()],
            ),
            ApkError::NoNativeLibs(path) => (
                CoreErrorType::ApkNoNativeLibs,
                "APK_NO_LIBS",
                vec![path.display().to_string()],
            ),
            ApkError::ElfParseFailed { entry, reason } => (
                CoreErrorType::ApkElfParseFailed,
                "APK_ELF_PARSE",
                vec![entry.clone(), reason.clone()],
            ),
            ApkError::NoQtDependency(path) => (
                CoreErrorType::ApkNoQtDependency,
                "APK_NO_QTDEP",
                vec![path.display().to_string()],
            ),
            ApkError::QtMinorNotDetected(path) => (
                CoreErrorType::ApkQtMinorNotDetected,
                "APK_NO_QTMIN",
                vec![path.display().to_string()],
            ),
            ApkError::NoAppLib { abi } => (
                CoreErrorType::ApkNoAppLib,
                "APK_NO_APPLIB",
                vec![abi.clone()],
            ),
            ApkError::MultipleAbis { abis } => (
                CoreErrorType::ApkMultipleAbis,
                "APK_MULTI_ABI",
                abis.clone(),
            ),
            ApkError::AbiNotFound { abi, abis } => (
                CoreErrorType::ApkAbiNotFound,
                "APK_NO_ABI",
                vec![abi.clone(), abis.join(", ")],
            ),
            ApkError::MissingTools { details } => (
                CoreErrorType::ApkMissingTools,
                "APK_NO_TOOL",
                vec![details.clone()],
            ),
            ApkError::AndroidSdkNotFound => {
                (CoreErrorType::ApkAndroidSdkNotFound, "APK_NO_SDK", vec![])
            }
            ApkError::NoBuildTools { sdk_path } => (
                CoreErrorType::ApkNoBuildTools,
                "APK_NO_BTOOLS",
                vec![sdk_path.display().to_string()],
            ),
            ApkError::DebugKeystoreNotFound(path) => (
                CoreErrorType::ApkDebugKeystoreNotFound,
                "APK_NO_KEY",
                vec![path.display().to_string()],
            ),
            ApkError::CommandFailed {
                command,
                code,
                stderr,
            } => (
                CoreErrorType::ApkCommandFailed,
                "APK_CMD_FAIL",
                vec![command.clone(), code.to_string(), stderr.clone()],
            ),
            ApkError::TempDirFailed(source) => (
                CoreErrorType::ApkTempDirFailed,
                "APK_TMPDIR",
                vec![source.to_string()],
            ),
            ApkError::NoMatchingPack {
                abi,
                qt_major,
                qt_minor,
            } => (
                CoreErrorType::ApkNoMatchingPack,
                "APK_NO_PACK",
                vec![abi.clone(), qt_major.to_string(), qt_minor.to_string()],
            ),
            ApkError::MissingAgentDeps { libs } => (
                CoreErrorType::ApkMissingAgentDeps,
                "APK_MISS_DEPS",
                libs.clone(),
            ),
            ApkError::NoDevices => (CoreErrorType::ApkNoDevices, "APK_NO_DEV", vec![]),
            ApkError::MultipleDevices { devices } => (
                CoreErrorType::ApkMultipleDevices,
                "APK_MULTI_DEV",
                devices.clone(),
            ),
            ApkError::AlreadyRunning { package, device } => (
                CoreErrorType::ApkAlreadyRunning,
                "APK_RUNNING",
                vec![package.clone(), device.clone()],
            ),
            ApkError::AdbFailed { command, stderr } => (
                CoreErrorType::ApkAdbFailed,
                "APK_ADB_FAIL",
                vec![command.clone(), stderr.clone()],
            ),
            ApkError::BadgingParseFailed { reason } => (
                CoreErrorType::ApkBadgingParseFailed,
                "APK_BADGE_PARSE",
                vec![reason.clone()],
            ),
            ApkError::AdbPortExhausted => {
                (CoreErrorType::ApkAdbPortExhausted, "APK_ADB_PORT", vec![])
            }
        };
        CoreError {
            err_type,
            abbr,
            params,
            message,
        }
    }
}

impl From<qtiva_session::SessionError> for CoreError {
    fn from(error: qtiva_session::SessionError) -> Self {
        use qtiva_session::SessionError;
        match error {
            SessionError::Config(error) => error.into(),
            SessionError::Mapping(error) => error.into(),
            SessionError::Platform(error) => error.into(),
            SessionError::Pack(error) => error.into(),
            SessionError::Apk(error) => error.into(),
            SessionError::Record(error) => error.into(),
            error => {
                let message = error.to_string();
                let (err_type, abbr, params) = match &error {
                    SessionError::NoParentDir(path) => (
                        CoreErrorType::SessionNoParentDir,
                        "SES_NO_PDIR",
                        vec![path.clone()],
                    ),
                    SessionError::ProfileNotFound { mode, profile } => (
                        CoreErrorType::SessionProfileNotFound,
                        "SES_NO_PROF",
                        vec![mode.clone(), profile.clone()],
                    ),
                    SessionError::ScriptNotFound(path) => (
                        CoreErrorType::SessionScriptNotFound,
                        "SES_NO_SCRIPT",
                        vec![path.display().to_string()],
                    ),
                    SessionError::DirCreation { path, source } => (
                        CoreErrorType::SessionDirCreation,
                        "SES_DIR_CREATE",
                        vec![path.display().to_string(), source.to_string()],
                    ),
                    SessionError::IsNotDir(path) => (
                        CoreErrorType::SessionIsNotDir,
                        "SES_NOT_DIR",
                        vec![path.display().to_string()],
                    ),
                    SessionError::FileWrite { path, source } => (
                        CoreErrorType::SessionFileWrite,
                        "SES_FILE_WRITE",
                        vec![path.display().to_string(), source.to_string()],
                    ),
                    SessionError::AppNotFound(app_id) => (
                        CoreErrorType::SessionAppNotFound,
                        "SES_NO_APP",
                        vec![app_id.clone()],
                    ),
                    SessionError::ProfileResolveError {
                        app_id,
                        platform,
                        hint,
                    } => {
                        let mut params = vec![app_id.clone(), platform.clone()];
                        if let Some(hint) = hint {
                            params.push(hint.clone());
                        }
                        (
                            CoreErrorType::SessionProfileResolveError,
                            "SES_PROF_RES",
                            params,
                        )
                    }
                    SessionError::RunCountOverflow => (
                        CoreErrorType::SessionRunCountOverflow,
                        "SES_RUN_OVF",
                        vec![],
                    ),
                    SessionError::Usage => (CoreErrorType::SessionUsage, "SES_USAGE", vec![]),
                    SessionError::ConflictingModes => (
                        CoreErrorType::SessionConflictingModes,
                        "SES_MODE_CONFLICT",
                        vec![],
                    ),
                    SessionError::NoConfigPath => {
                        (CoreErrorType::SessionNoConfigPath, "SES_NO_CFG", vec![])
                    }
                    SessionError::NoMode => (CoreErrorType::SessionNoMode, "SES_NO_MODE", vec![]),
                    SessionError::UnknownArgument(arg) => (
                        CoreErrorType::SessionUnknownArgument,
                        "SES_UNK_ARG",
                        vec![arg.clone()],
                    ),
                    SessionError::ScriptsInRecord => (
                        CoreErrorType::SessionScriptsInRecord,
                        "SES_SCRIPT_REC",
                        vec![],
                    ),
                    SessionError::Config(_)
                    | SessionError::Mapping(_)
                    | SessionError::Platform(_)
                    | SessionError::Pack(_)
                    | SessionError::Apk(_)
                    | SessionError::Record(_) => unreachable!(),
                };
                CoreError {
                    err_type,
                    abbr,
                    params,
                    message,
                }
            }
        }
    }
}

impl From<qtiva_recorder::RecordError> for CoreError {
    fn from(error: qtiva_recorder::RecordError) -> Self {
        use qtiva_recorder::RecordError;
        let (err_type, abbr, params) = match &error {
            RecordError::OutputDirIo { path, source } => (
                CoreErrorType::RecordOutputDirIo,
                "REC_DIR_IO",
                vec![path.display().to_string(), source.to_string()],
            ),
            RecordError::OutputDirScan { path, source } => (
                CoreErrorType::RecordOutputDirScan,
                "REC_DIR_SCAN",
                vec![path.display().to_string(), source.to_string()],
            ),
            RecordError::ScriptWrite { path, source } => (
                CoreErrorType::RecordScriptWrite,
                "REC_SCR_WRT",
                vec![path.display().to_string(), source.to_string()],
            ),
            error => {
                let abbr = match error {
                    RecordError::MissingLiveInstance { .. } => "REC_MIS_INST",
                    RecordError::DuplicateLaunch { .. } => "REC_DUB_LNCH",
                    RecordError::InvalidJsonParams { .. } => "REC_INV_JSON",
                    RecordError::InvalidVerificationValue { .. } => "REC_INV_VRF",
                    RecordError::ParamsMustBeObject { .. } => "REC_NO_OBJ",
                    RecordError::UnsupportedAction { .. } => "REC_UNKW_ACT",
                    RecordError::MissingParam { .. } => "REC_MIS_PARAM",
                    RecordError::InvalidEnumValue { .. } => "REC_INV_ENUM",
                    RecordError::InvalidParamType { .. } => "REC_INV_PARAM",
                    RecordError::EmptyGeneratedFilename { .. } => "REC_EMP_FLNM",
                    RecordError::OutputDirIo { .. }
                    | RecordError::OutputDirScan { .. }
                    | RecordError::ScriptWrite { .. } => unreachable!(),
                };
                (CoreErrorType::RecordUnexpected, abbr, vec![])
            }
        };

        CoreError {
            err_type,
            abbr,
            params,
            message: error.to_string(),
        }
    }
}
