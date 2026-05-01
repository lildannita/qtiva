#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::SetText.
class SetTextHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    bool isReady(QObject *target, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::TypeText.
class TypeTextHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    bool isReady(QObject *target, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};
} // namespace qtiva::agent::playback::handlers
