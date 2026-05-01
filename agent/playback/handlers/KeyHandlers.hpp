#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::KeyEvent.
class KeyEventHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};
} // namespace qtiva::agent::playback::handlers
