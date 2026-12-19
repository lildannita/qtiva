#pragma once

#include <QString>
#include <QJsonValue>
#include <functional>

#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/gesture_target.hpp"

namespace qtiva::agent::playback {
class GuiBridge;
struct ActionOutcome {
    qtiva::ipc::playback::Error errorCode = qtiva::ipc::playback::Error::None;
    QString objectClass;
    QString missingProperty;
    QString diagnostic;

    // Set together with errorCode == VerificationFailed - carries the
    // last observed property value and the user-supplied expected value
    // so the daemon can build a precise localised message
    QString actualValue;
    QString expectedValue;

    QJsonValue result;

    // A gesture refused before it acted: its point is not in sight, see dispatchInSight()
    bool outOfSight = false;

    ActionOutcome() = default;

    void fromResolution(gestures::TargetResolutionBase &&res) noexcept
    {
        errorCode = res.errorCode;
        objectClass = std::move(res.objectClass);
        diagnostic = std::move(res.diagnostic);
        outOfSight = res.outOfSight;
    }

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }

    /// The target passed the dispatcher's readiness check and was destroyed
    /// before the action got to it.
    void setTargetGone() noexcept
    {
        errorCode = qtiva::ipc::playback::Error::ObjectNotFound;
        diagnostic = QStringLiteral("target was destroyed before the action could run");
    }

    /// Runs `work` inside the GUI thread via GuiBridge. `work` writes its own
    /// errors (if any) into the shared Inner. Returns a GestureResult based on
    /// both the GuiBridge outcome and Inner's recorded error.
    static ActionOutcome dispatch(GuiBridge *bridge, int timeoutMs,
                                  std::function<void(ActionOutcome &)> work) noexcept;
};
} // namespace qtiva::agent::playback