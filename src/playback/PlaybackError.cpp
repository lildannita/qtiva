#include "PlaybackError.hpp"

#include <QCoreApplication>

namespace qtiva::playback {
QString formatPlaybackError(ipc::playback::Error code, const ErrorFormatContext &ctx,
                            const ErrorDetails &details)
{
    const auto commandToken = QString::fromLatin1(ipc::playback::commandName(ctx.command));
    switch (code) {
    case ipc::playback::Error::None:
        return {};
    case ipc::playback::Error::Timeout:
        return QCoreApplication::translate(
                   "PlaybackError",
                   "Timed out after %1 ms while waiting for '%2' (command '%3', path '%4')")
            .arg(ctx.timeoutMs)
            .arg(ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId, commandToken,
                 ctx.targetPath);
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
            .arg(ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId, ctx.targetPath);
    case ipc::playback::Error::ObjectNotInteractable:
        if (!details.missingProperty.isEmpty()) {
            return QCoreApplication::translate("PlaybackError",
                                               "Object '%1' cannot be used with command '%2' - its "
                                               "class is missing the '%3' property")
                .arg(ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId, commandToken,
                     details.missingProperty);
        }
        return QCoreApplication::translate("PlaybackError",
                                           "Object '%1' is not interactable for command '%2'")
            .arg(ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId, commandToken);
    case ipc::playback::Error::PropertyNotFound:
        return QCoreApplication::translate("PlaybackError", "Object '%1' has no property '%2'")
            .arg(ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId, details.missingProperty);
    case ipc::playback::Error::UnsupportedObject:
        if (!details.objectClass.isEmpty()) {
            return QCoreApplication::translate(
                       "PlaybackError",
                       "Command '%1' is not supported on objects of class '%2' (object '%3')")
                .arg(commandToken, details.objectClass,
                     ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId);
        }
        return QCoreApplication::translate("PlaybackError",
                                           "Object '%1' is not supported by command '%2'")
            .arg(ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId, commandToken);
    case ipc::playback::Error::ActionFailed:
        return QCoreApplication::translate("PlaybackError", "Command '%1' failed on '%2'")
            .arg(commandToken, ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId);
    case ipc::playback::Error::InternalError:
        return QCoreApplication::translate(
                   "PlaybackError", "Internal agent error while running command '%1' on '%2'")
            .arg(commandToken, ctx.mappingId.isEmpty() ? ctx.targetPath : ctx.mappingId);
    }
    Q_UNREACHABLE();
}
} // namespace qtiva::playback
