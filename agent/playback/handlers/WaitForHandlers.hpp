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

/// Maps to IPC command Command::FindDelegate. The dispatcher finds the
/// delegate and puts the key it keeps the delegate's row under into
/// ActionContext::targetInfo, which goes back to the script.
class FindDelegateHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override
    {
        const auto key = QLatin1String(qtiva::ipc::playback::key::kDelegateKey);
        Q_ASSERT_X(ctx.targetInfo.contains(key), "FindDelegateHandler", "no key for the delegate");
        ActionOutcome outcome;
        outcome.result = QJsonObject{ { key, ctx.targetInfo.value(key) } };
        return outcome;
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
