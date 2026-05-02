#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::CloseDialog.
class CloseDialogHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        // TODO: Currently, CreatedOnly is set because accessibility isn't universal
        // for all windows/dialogs. In theory, CreatedOnly is sufficient, but we need
        // to take a closer look at this issue.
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
        // TODO: Currently, CreatedOnly is set because accessibility isn't universal
        // for all windows/dialogs. In theory, CreatedOnly is sufficient, but we need
        // to take a closer look at this issue.
        return ConditionKind::CreatedOnly;
    }
    bool isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};
} // namespace qtiva::agent::playback::handlers
