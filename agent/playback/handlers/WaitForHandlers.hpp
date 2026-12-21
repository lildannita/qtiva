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

/// Maps to IPC commands Command::FindDelegate and Command::FindDelegates. The
/// dispatcher finds the delegates and puts the keys it keeps their rows under
/// into ActionContext::targetInfo, which go back to the script: one key, or an
/// array of them.
class FindDelegateHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override
    {
        const auto single = QLatin1String(qtiva::ipc::playback::key::kDelegateKey);
        const auto all = QLatin1String(qtiva::ipc::playback::key::kDelegateKeys);
        const auto key = ctx.targetInfo.contains(single) ? single : all;
        Q_ASSERT_X(ctx.targetInfo.contains(key), "FindDelegateHandler",
                   "no keys for the delegates");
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
