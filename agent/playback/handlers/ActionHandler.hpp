#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QString>

#include <optional>

#include "playback/ActionOutcome.hpp"
#include "playback/LiveTarget.hpp"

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
    /// Target object, already resolved by the dispatcher. Empty only for
    /// handlers whose conditionKind() is None; for the others the dispatcher
    /// sets it before isReady() and perform(). The AUT is free to destroy
    /// the object between the dispatcher's readiness check and the moment
    /// perform() gets to it: call get() on the GUI thread only, and only
    /// after checking it is still there.
    std::optional<LiveTarget> target;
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
        // Called on the dispatcher's GUI step right after it set the target,
        // so the object is still alive here
        return isReady(ctx.target.has_value() ? ctx.target->get() : nullptr, outcome);
    }

    /// Executes the action. Called on the playback thread AFTER the
    /// dispatcher has observed the required ConditionKind and isReady()
    /// returned true. Handlers that need GUI work use ctx.guiBridge -
    /// never call GUI-affine code directly here. By the time that GUI
    /// work runs the target may be gone (see ActionContext::target).
    virtual ActionOutcome perform(const ActionContext &ctx) noexcept = 0;
};
} // namespace qtiva::agent::playback::handlers
