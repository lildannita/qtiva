#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::CloseDialog.
class CloseDialogHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    bool isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::CloseWindow.
class CloseWindowHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    bool isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};
} // namespace qtiva::agent::playback::handlers
