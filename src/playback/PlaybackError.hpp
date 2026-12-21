#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include "common/ipc_playback_protocol.hpp"

namespace qtiva::playback {
/// Context the daemon already knows about a request - used to fill in the
/// %1, %2 ... placeholders of localised error messages without having to
/// receive the same data back from the agent.
struct ErrorFormatContext {
    QString appId;
    QString mappingId;
    QString targetPath;
    QJsonObject delegateQuery;
    int timeoutMs = 0;
    ipc::playback::Command command = ipc::playback::Command::Unknown;
};

/// Optional structured fields the agent reported alongside an error code.
struct ErrorDetails {
    QString objectClass;
    QString missingProperty;
    // The agent's reason in plain English, appended to the message
    QString diagnostic;
    // For Error::VerificationFailed
    QJsonValue actualValue{ QJsonValue::Undefined };
    QString actualType;
    QJsonValue expectedValue{ QJsonValue::Undefined };
};

/// Builds a localised, user-visible message for a non-zero playback error.
/// The agent's diagnostic, if any, is appended untranslated.
QString formatPlaybackError(ipc::playback::Error code, const ErrorFormatContext &ctx,
                            const ErrorDetails &details);
} // namespace qtiva::playback
