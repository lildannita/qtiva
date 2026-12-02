#include "PlaybackError.hpp"

#include <QCoreApplication>

namespace qtiva::playback {
static QString formatByCode(ipc::playback::Error code, const ErrorFormatContext &ctx,
                            const ErrorDetails &details)
{
    const auto commandToken = QString::fromLatin1(ipc::playback::commandName(ctx.command));
    const auto objId = ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId;
    switch (code) {
    case ipc::playback::Error::None:
        return {};
    case ipc::playback::Error::Timeout:
        return QCoreApplication::translate(
                   "PlaybackError",
                   "Timed out after %1 ms while waiting for '%2' (command '%3', path '%4')")
            .arg(ctx.timeoutMs)
            .arg(objId, commandToken, ctx.targetPath);
    case ipc::playback::Error::InvalidRequest:
        return QCoreApplication::translate("PlaybackError",
                                           "Internal protocol error while issuing command '%1'")
            .arg(commandToken);
    case ipc::playback::Error::UnsupportedCommand:
        return QCoreApplication::translate(
                   "PlaybackError", "Command '%1' is not supported by the agent attached to '%2'")
            .arg(commandToken, ctx.appId);
    case ipc::playback::Error::ObjectNotFound:
        return QCoreApplication::translate("PlaybackError", "Object '%1' was not found (path '%2')")
            .arg(objId, ctx.targetPath);
    case ipc::playback::Error::ObjectNotInteractable:
        if (!details.missingProperty.isEmpty()) {
            return QCoreApplication::translate("PlaybackError",
                                               "Object '%1' cannot be used with command '%2' - its "
                                               "class is missing the '%3' property")
                .arg(objId, commandToken, details.missingProperty);
        }
        return QCoreApplication::translate("PlaybackError",
                                           "Object '%1' is not interactable for command '%2'")
            .arg(objId, commandToken);
    case ipc::playback::Error::PropertyNotFound:
        return QCoreApplication::translate("PlaybackError", "Object '%1' has no property '%2'")
            .arg(objId, details.missingProperty);
    case ipc::playback::Error::UnsupportedObject:
        if (!details.objectClass.isEmpty()) {
            return QCoreApplication::translate(
                       "PlaybackError",
                       "Command '%1' is not supported on objects of class '%2' (object '%3')")
                .arg(commandToken, details.objectClass, objId);
        }
        return QCoreApplication::translate("PlaybackError",
                                           "Object '%1' is not supported by command '%2'")
            .arg(objId, commandToken);
    case ipc::playback::Error::ActionFailed:
        return QCoreApplication::translate("PlaybackError", "Command '%1' failed on '%2'")
            .arg(commandToken, objId);
    case ipc::playback::Error::InternalError:
        return QCoreApplication::translate(
                   "PlaybackError", "Internal agent error while running command '%1' on '%2'")
            .arg(commandToken, objId);
    case ipc::playback::Error::UnsupportedEnum:
        return QCoreApplication::translate(
                   "PlaybackError",
                   "Command '%1' uses a ChangeType value that is not valid for object '%2'")
            .arg(commandToken, objId);
    case ipc::playback::Error::VerificationFailed: {
        if (!details.missingProperty.isEmpty()) {
            return QCoreApplication::translate(
                       "PlaybackError",
                       "Verification failed for '%1': property '%2' has value '%3', expected '%4'")
                .arg(objId, details.missingProperty, details.actualValue, details.expectedValue);
        }
        return QCoreApplication::translate(
                   "PlaybackError", "Verification failed for '%1': value is '%2', expected '%3'")
            .arg(objId, details.actualValue, details.expectedValue);
    }
    }
    Q_UNREACHABLE();
}

QString formatPlaybackError(ipc::playback::Error code, const ErrorFormatContext &ctx,
                            const ErrorDetails &details)
{
    auto message = formatByCode(code, ctx, details);
    // The agent's diagnostic is English and not localised, but it is often the
    // actual reason ("index 5 is out of range [0, 3)"), so it is kept
    if (!message.isEmpty() && !details.diagnostic.isEmpty()) {
        message += QStringLiteral(": ") + details.diagnostic;
    }
    return message;
}
} // namespace qtiva::playback
