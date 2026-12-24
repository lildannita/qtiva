#include "cpp/CoreError.hpp"

#include <QCoreApplication>
#include "cpp/CoreErrorType.hpp"

namespace {
static QString joinParams(const qtiva::core::CoreError &error,
                          const QString &sep = QStringLiteral(", "))
{
    const auto size = error.params_count();
    assert(size >= 1);

    QString out;
    for (size_t i = 0; i < size; ++i) {
        if (i > 0) {
            out += sep;
        }
        out += error.param_at(i);
    }
    return out;
}
} // namespace

namespace qtiva::core {
QString CoreError::display() const noexcept
{
    switch (err_type()) {
    case CoreErrorType::Unknown:
        return QCoreApplication::translate("CoreError", "Unknown error: %1").arg(message());
    case CoreErrorType::ConfigEmptyPath:
        return QCoreApplication::translate("CoreError", "Config path is empty");
    case CoreErrorType::ConfigEmptyVar:
        return QCoreApplication::translate("CoreError", "Config contains empty variable reference");
    case CoreErrorType::ConfigUnclosedVar:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "Config contains unclosed variable reference: %1")
            .arg(param_at(0));
    case CoreErrorType::ConfigUnknownQtivaVar:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "Unknown variable '%1' (available: "
                                           "${qtiva:run_tmp_dir}, ${qtiva:script_tmp_dir})")
            .arg(param_at(0));
    case CoreErrorType::ConfigQtivaVarNotAllowed:
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "'%1': temporary directories are available only in 'args', 'env' "
                                "and 'working_dir' of desktop profiles")
            .arg(param_at(0));
    case CoreErrorType::ConfigNoParentDir:
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "Failed to determine parent directory for config path: '%1'")
            .arg(param_at(0));
    case CoreErrorType::ConfigDotenv:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Failed to read/parse .env file: %1")
            .arg(param_at(0));
    case CoreErrorType::ConfigIo:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Failed to read config file: %1")
            .arg(param_at(0));
    case CoreErrorType::ConfigYaml:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "YAML syntax error: %1").arg(param_at(0));
    case CoreErrorType::ConfigMissingField:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Missing required field: %1")
            .arg(param_at(0));
    case CoreErrorType::ConfigInvalidFieldValue:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "Invalid value for field '%1': '%2' (expected: %3)")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigInvalidDuration:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Invalid duration '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigMissingAppField:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "App '%1': missing required field '%2'")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigNoProfiles:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "App '%1': no profiles defined")
            .arg(param_at(0));
    case CoreErrorType::ConfigUnknownProfilePlatform:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "App '%1', profile '%2': unknown platform")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigEmptyProfileSuffix:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "App '%1', profile '%2': empty suffix")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigUnresolvedVar:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "App '%1', profile '%2': unresolved variable '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigMissingProfileField:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "App '%1', profile '%2': missing required field '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigCopyOfNotFound:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "App '%1': copy_of references non-existent app '%2'")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigCopyOfCircularChain:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "App '%1': circular copy_of chain: %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigInvalidProfileFields:
        assert(params_count() == 4);
        return QCoreApplication::translate(
                   "CoreError", "App '%1', profile '%2': invalid fields for platform '%3': %4")
            .arg(param_at(0), param_at(1), param_at(2), param_at(3));
    case CoreErrorType::ConfigReservedEnvKey:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "Reserved environment key '%1' in %2: keys starting "
                                           "with 'QTIVA_' are reserved for internal use")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ConfigInvalidIntentExtraKey:
        assert(params_count() == 3);
        return QCoreApplication::translate(
                   "CoreError", "App '%1', profile '%2': invalid intent extra key '%3': must start "
                                "with a type prefix (es_, ez_, el_, ei_, ef_, eu_, esa_, eia_, "
                                "ela_) followed by a non-empty name")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigIntentExtraTypeMismatch:
        assert(params_count() == 5);
        return QCoreApplication::translate("CoreError",
                                           "App '%1', profile '%2': intent extra '%3': value type "
                                           "mismatch (expected %4, got %5)")
            .arg(param_at(0), param_at(1), param_at(2), param_at(3), param_at(4));
    case CoreErrorType::ConfigReservedIntentExtraName:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError", "App '%1', profile '%2': intent extra name "
                                                        "'%3' starts with reserved prefix 'QTIVA_'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigInvalidSectionProfileName:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError", "%1 profile '%2': must start with '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigEmptySectionProfileSuffix:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError", "%1 profile '%2': empty suffix after '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigMissingSectionProfileRequiredField:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "%1 profile '%2': missing required field '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigSectionCopyOfNotFound:
        assert(params_count() == 3);
        return QCoreApplication::translate(
                   "CoreError", "%1 profile '%2': copy_of references non-existent profile '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ConfigSectionCopyOfCircularChain:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "%1 profile '%2': circular copy_of chain: %3")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::MappingEmptyPath:
        return QCoreApplication::translate("CoreError", "Mapping path is empty");
    case CoreErrorType::MappingIo:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to read mapping file '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::MappingYaml:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "YAML syntax error in mapping file '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::MappingMissingField:
        assert(params_count() == 3);
        return QCoreApplication::translate(
                   "CoreError", "Mapping file '%1': entry #%2: missing required field '%3'")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::MappingInvalidId:
        assert(params_count() == 3);
        return QCoreApplication::translate(
                   "CoreError", "Mapping file '%1': entry #%2: id '%3' is invalid - must match "
                                "[a-zA-Z_][a-zA-Z0-9_]* and be at most 128 characters")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::MappingEmptyEntryPath:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "Mapping file '%1': entry #%2: path is empty")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::MappingEmptyPathSegment:
        assert(params_count() == 3);
        return QCoreApplication::translate(
                   "CoreError", "Mapping file '%1': entry #%2: path '%3' contains empty segment")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::MappingDuplicateId:
        assert(params_count() == 4);
        return QCoreApplication::translate("CoreError",
                                           "Mapping file '%1': duplicate id '%2' (first at entry "
                                           "#%3, duplicate at entry #%4)")
            .arg(param_at(0), param_at(1), param_at(2), param_at(3));
    case CoreErrorType::MappingNotASequence:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "Mapping file '%1': expected a YAML sequence (list of "
                                           "entries), got a different type")
            .arg(param_at(0));
    case CoreErrorType::PackNoPacksDir:
        return QCoreApplication::translate(
            "CoreError",
            "No packs directory found (set QTIVA_PACKS_DIR or install packs to a system location)");
    case CoreErrorType::PackPacksDirEnvInvalid:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "QTIVA_PACKS_DIR is not a directory: '%1'")
            .arg(param_at(0));
    case CoreErrorType::PackNoPacksFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "No qtiva packs found in directories: %1")
            .arg(param_at(0));
    case CoreErrorType::PackPacksDirReadFailed:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to read packs directory '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::PackManifestReadFailed:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to read manifest '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::PackManifestParseFailed:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to parse manifest '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::PlatformEmptyPath:
        return QCoreApplication::translate("CoreError", "Binary path is empty");
    case CoreErrorType::PlatformBinaryNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Binary path does not exist: %1")
            .arg(param_at(0));
    case CoreErrorType::PlatformIo:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to read binary '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::PlatformParseFailed:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to parse binary '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::PlatformUnsupportedFormat:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Unsupported binary format in '%1'")
            .arg(param_at(0));
    case CoreErrorType::PlatformUnknownElfArch:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Unknown ELF architecture: e_machine=%1")
            .arg(param_at(0));
    case CoreErrorType::PlatformUnknownMachOArch:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Unknown Mach-O architecture: cputype=%1")
            .arg(param_at(0));
    case CoreErrorType::PlatformUnknownPeArch:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Unknown PE architecture: machine=%1")
            .arg(param_at(0));
    case CoreErrorType::PlatformNoQtDependency:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "No Qt dependency found in '%1'")
            .arg(param_at(0));
    case CoreErrorType::PlatformQtLibDirNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "Failed to determine Qt library directory from binary '%1'. Ensure "
                                "the application is properly linked with Qt (RPATH/RUNPATH set, or "
                                "Qt installed in a standard system path).")
            .arg(param_at(0));
    case CoreErrorType::PlatformNoMatchingPack:
        assert(params_count() == 5);
        return QCoreApplication::translate(
                   "CoreError", "No matching pack found for %1-%2-qt%3%4 (searched in: %5)")
            .arg(param_at(0), param_at(1), param_at(2), param_at(3), param_at(4));
    case CoreErrorType::PlatformAgentNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Agent library not found in pack: %1")
            .arg(param_at(0));
    case CoreErrorType::PlatformQtDepsNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Qt deps directory not found in pack: %1")
            .arg(param_at(0));
    case CoreErrorType::PlatformLaunchNotSupported:
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "Platform '%1' is not yet supported for launch command generation")
            .arg(param_at(0));
    case CoreErrorType::PlatformMissingAgentDeps:
        return QCoreApplication::translate(
                   "CoreError",
                   "Missing Qt libraries required by the agent: %1. Ensure the AUT's Qt "
                   "installation is complete, or enable 'unsafe_pack_libs_fallback'.")
            .arg(joinParams(*this));
    case CoreErrorType::ApkEmptyPath:
        return QCoreApplication::translate("CoreError", "APK path is empty");
    case CoreErrorType::ApkApkNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "APK not found: %1").arg(param_at(0));
    case CoreErrorType::ApkIo:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to read APK '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ApkZipError:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to open APK as ZIP '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ApkNoNativeLibs:
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "No native libraries found in APK (missing lib/ directory): %1")
            .arg(param_at(0));
    case CoreErrorType::ApkElfParseFailed:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "Failed to parse ELF from APK entry '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ApkNoQtDependency:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "No Qt dependency found in APK: %1")
            .arg(param_at(0));
    case CoreErrorType::ApkQtMinorNotDetected:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "Failed to determine Qt minor version from APK: %1")
            .arg(param_at(0));
    case CoreErrorType::ApkNoAppLib:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "No main application .so found in APK lib/%1/")
            .arg(param_at(0));
    case CoreErrorType::ApkMultipleAbis:
        return QCoreApplication::translate("CoreError", "Multiple ABI directories found in APK: "
                                                        "%1. Specify 'architecture' in the config.")
            .arg(joinParams(*this));
    case CoreErrorType::ApkAbiNotFound:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "APK has no libraries for '%1' ('architecture' in the "
                                           "config), only for: %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ApkMissingTools:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Required tools not found: %1")
            .arg(param_at(0));
    case CoreErrorType::ApkAndroidSdkNotFound:
        return QCoreApplication::translate(
            "CoreError",
            "Android SDK not found (set ANDROID_HOME, ANDROID_SDK, or ANDROID_SDK_ROOT)");
    case CoreErrorType::ApkNoBuildTools:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "No build-tools found in Android SDK: %1")
            .arg(param_at(0));
    case CoreErrorType::ApkDebugKeystoreNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Debug keystore not found at %1")
            .arg(param_at(0));
    case CoreErrorType::ApkCommandFailed:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "External command failed: %1 (exit code: %2)\n%3")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ApkTempDirFailed:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Failed to create temporary directory: %1")
            .arg(param_at(0));
    case CoreErrorType::ApkNoMatchingPack:
        assert(params_count() == 3);
        return QCoreApplication::translate("CoreError",
                                           "No matching pack found for android-%1-qt%2%3")
            .arg(param_at(0), param_at(1), param_at(2));
    case CoreErrorType::ApkMissingAgentDeps:
        return QCoreApplication::translate(
                   "CoreError",
                   "Missing Qt libraries required by the agent: %1. Provide them via 'qt_libs' in "
                   "the Android profile or enable 'unsafe_pack_libs_fallback'.")
            .arg(joinParams(*this));
    case CoreErrorType::ApkNoDevices:
        return QCoreApplication::translate("CoreError", "No Android devices connected");
    case CoreErrorType::ApkMultipleDevices:
        return QCoreApplication::translate(
                   "CoreError", "Multiple devices connected, specify 'device' in config: %1")
            .arg(joinParams(*this));
    case CoreErrorType::ApkAlreadyRunning:
        assert(params_count() == 2);
        return QCoreApplication::translate(
                   "CoreError",
                   "'%1' is already running on '%2': close it before launching it again, Android "
                   "keeps one copy of an app")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ApkAdbFailed:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "ADB command failed: %1\n%2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::ApkBadgingParseFailed:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "Failed to parse package/activity from APK: %1")
            .arg(param_at(0));
    case CoreErrorType::ApkAdbPortExhausted:
        return QCoreApplication::translate(
            "CoreError", "ADB port range exhausted (all ports busy or u16 overflow)");
    case CoreErrorType::RecordOutputDirIo:
        return QCoreApplication::translate(
                   "CoreError",
                   "Failed to prepare output directory '%1' while saving generated script: %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::RecordOutputDirScan:
        return QCoreApplication::translate(
                   "CoreError",
                   "Failed to scan output directory '%1' while saving generated script: %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::RecordScriptWrite:
        return QCoreApplication::translate("CoreError", "Failed to write generated script '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::RecordUnexpected:
        return QCoreApplication::translate("CoreError",
                                           "Unexpected error while saving generated script: ")
            .arg(abbr());
    case CoreErrorType::SessionNoParentDir:
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "Failed to determine parent directory for config path '%1'")
            .arg(param_at(0));
    case CoreErrorType::SessionProfileNotFound:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "%1 profile '%2' not found in configuration")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::SessionScriptNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Script not found: %1").arg(param_at(0));
    case CoreErrorType::SessionDirCreation:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to create directory '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::SessionIsNotDir:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Is not a directory: '%1'")
            .arg(param_at(0));
    case CoreErrorType::SessionFileWrite:
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError", "Failed to write file '%1': %2")
            .arg(param_at(0), param_at(1));
    case CoreErrorType::SessionAppNotFound:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError",
                                           "Application '%1' not found in configuration")
            .arg(param_at(0));
    case CoreErrorType::SessionProfileResolveError: {
        if (params_count() == 3) {
            return QCoreApplication::translate(
                       "CoreError", "No matching profile for app '%1' on platform '%2' (hint: %3)")
                .arg(param_at(0), param_at(1), param_at(2));
        }
        assert(params_count() == 2);
        return QCoreApplication::translate("CoreError",
                                           "No matching profile for app '%1' on platform '%2'")
            .arg(param_at(0), param_at(1));
    }
    case CoreErrorType::SessionRunCountOverflow:
        return QCoreApplication::translate("CoreError", "Run counter overflow (u16 exhausted)");
    case CoreErrorType::SessionUsage:
        return QCoreApplication::translate("CoreError",
                                           "Usage: qtiva <config_path> --record[-<name>] | "
                                           "--playback[-<name>] [--script <path>]... "
                                           "[--keep-tmp] | --setup-editor [--lang ru|en] | "
                                           "--update-ids [--check], or qtiva --version");
    case CoreErrorType::SessionConflictingModes:
        return QCoreApplication::translate("CoreError",
                                           "Cannot specify both --record and --playback");
    case CoreErrorType::SessionNoConfigPath:
        return QCoreApplication::translate("CoreError", "No config path provided");
    case CoreErrorType::SessionNoMode:
        return QCoreApplication::translate("CoreError",
                                           "No mode specified (--record or --playback)");
    case CoreErrorType::SessionUnknownArgument:
        assert(params_count() == 1);
        return QCoreApplication::translate("CoreError", "Unknown argument: %1").arg(param_at(0));
    case CoreErrorType::SessionScriptsInRecord:
        return QCoreApplication::translate("CoreError", "--script is for --playback only");
    }
    Q_UNREACHABLE();
}
} // namespace qtiva::core
