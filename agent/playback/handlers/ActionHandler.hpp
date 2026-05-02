#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/gesture_result.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::playback {
class GuiBridge;
} // namespace qtiva::agent::playback

namespace qtiva::agent::playback::handlers {
/// What the dispatcher must observe about the target BEFORE calling the
/// handler's perform().
enum class ConditionKind {
    /// Action does not depend on any AUT object - target lookup is skipped
    /// entirely. Used for queries that read AUT-process-level state
    /// (environment variables etc).
    None,
    /// Object exists in the agent's tracked model - it has been created
    /// and not yet destroyed. Nothing more is checked.
    CreatedOnly,
    /// Object exists AND is runtime-accessible (visible + enabled, where
    /// the class supports those properties).
    Accessible,
};

/// Everything a handler needs at the point of executing its action.
struct ActionContext {
    /// Target object, already resolved by the dispatcher.
    QObject *target = nullptr;
    /// Full original request payload - handlers read action-specific
    /// params (e.g. "text", "button", "x", "y") from here.
    QJsonObject params;
    /// Sync-call helper into the GUI thread. Handlers must use this for
    /// any work that touches QObjects from the AUT (gestures, property
    /// reads, QtTest calls).
    GuiBridge *guiBridge = nullptr;
    /// Budget for a single GUI round-trip (not the full wait timeout -
    /// that's already been spent by the dispatcher while polling for
    /// readiness). Chosen so that a normal gesture completes well inside
    /// it and a gesture that opens a nested event loop is detected.
    int guiTimeoutMs = 1000;
};

/// Result of executing a handler's perform().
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

    ActionOutcome() = default;
    explicit ActionOutcome(gestures::GestureResult &&gr) noexcept
        : errorCode(gr.errorCode)
        , objectClass(std::move(gr.objectClass))
        , missingProperty(std::move(gr.missingProperty))
        , diagnostic(std::move(gr.diagnostic))
    {
    }

    explicit ActionOutcome(gestures::Inner &&inner) noexcept
        : errorCode(inner.errorCode)
        , objectClass(std::move(inner.objectClass))
        , missingProperty(std::move(inner.missingProperty))
        , diagnostic(std::move(inner.diagnostic))
    {
    }

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }
};

/// Base class for all playback action handlers
class ActionHandler {
public:
    virtual ~ActionHandler() = default;

    /// What level of readiness the dispatcher must observe before calling
    /// perform(). Checked once per poll tick.
    virtual ConditionKind conditionKind() const noexcept = 0;

    /// Optional handler-specific precondition. Runs on the GUI thread!
    /// Typical use: verify the target is of an expected class (e.g. a QAbstractButton).
    /// Used in most cases.
    virtual bool isReady(QObject *target, ActionOutcome *outcome) const noexcept
    {
        Q_UNUSED(target);
        Q_UNUSED(outcome);
        return true;
    }
    /// Used (overridden) in cases when we need to wait not just for an object to be ready,
    /// but for a specific condition to be met, which may require parameters (e.g. verify).
    virtual bool isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
    {
        return isReady(ctx.target, outcome);
    }

    /// Executes the action. Called on the playback thread AFTER the
    /// dispatcher has observed the required ConditionKind and isReady()
    /// returned true. Handlers that need GUI work use ctx.guiBridge -
    /// never call GUI-affine code directly here.
    virtual ActionOutcome perform(const ActionContext &ctx) noexcept = 0;
};
} // namespace qtiva::agent::playback::handlers
