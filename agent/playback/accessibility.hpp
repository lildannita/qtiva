#pragma once

#include <QString>

#include "common/ipc_playback_protocol.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::playback {
struct AccessibilityCheck {
    bool accessible = false;
    qtiva::ipc::playback::Error hardErrorCode = qtiva::ipc::playback::Error::None;
    QString missingProperty;

    bool ok() const noexcept
    {
        return hardErrorCode == qtiva::ipc::playback::Error::None;
    }
};

/// Helper for deciding whether an AUT object is ready for interaction.
/// GUI thread only!
AccessibilityCheck checkAccessibility(const QObject *object) noexcept;
} // namespace qtiva::agent::playback
