#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::MouseClick.
class MouseClickHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::MouseDblClick.
class MouseDblClickHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::WheelEvent.
class WheelEventHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::MouseHold.
class MouseHoldHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};
} // namespace qtiva::agent::playback::handlers
