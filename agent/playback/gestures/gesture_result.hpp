#pragma once

#include <QString>
#include <functional>

#include "gesture_target.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace qtiva::agent::playback {
class GuiBridge;
}

namespace qtiva::agent::playback::gestures {

// TODO: Combine structures ActionOutcome+GestureResult+Inner into one

/// Mutable failure info shared between the playback thread and the GUI-thread
/// callback. The callback writes into it; the playback thread reads it after
/// the GuiBridge outcome is known. Shared via shared_ptr because the
/// callback may outlive the caller's stack frame when the gesture opens a
/// nested event loop (GuiBridge returns EnteredNestedLoop early).
struct Inner {
    qtiva::ipc::playback::Error errorCode = qtiva::ipc::playback::Error::None;
    QString objectClass;
    QString missingProperty;
    QString diagnostic;

    Inner() = default;

    void fromResolution(gestures::TargetResolutionBase &&res) noexcept
    {
        errorCode = res.errorCode;
        objectClass = std::move(res.objectClass);
        diagnostic = std::move(res.diagnostic);
    }

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }
};

/// Outcome of a synthetic gesture
struct GestureResult {
    qtiva::ipc::playback::Error errorCode = qtiva::ipc::playback::Error::None;
    QString objectClass;
    QString missingProperty;
    QString diagnostic;

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }
};

/// Runs `work` inside the GUI thread via GuiBridge. `work` writes its own
/// errors (if any) into the shared Inner. Returns a GestureResult based on
/// both the GuiBridge outcome and Inner's recorded error.
GestureResult dispatch(GuiBridge *bridge, int timeoutMs,
                       std::function<void(Inner &)> work) noexcept;
} // namespace qtiva::agent::playback::gestures