#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to IPC command Command::WaitFor.
/// Succeeds when the target object is both tracked and accessible
/// (visible + enabled where applicable). For classes without a meaningful
/// `visible` property (QAction, QQuickItemView) this degrades to the
/// waitForCreation semantics.
class WaitForHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override
    {
        Q_UNUSED(ctx);
        return {};
    }
};

/// Maps to IPC command Command::WaitForCreation.
/// Succeeds as soon as the target object exists in the agent's tracked model.
class WaitForCreationHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override
    {
        Q_UNUSED(ctx);
        return {};
    }
};
} // namespace qtiva::agent::playback::handlers
