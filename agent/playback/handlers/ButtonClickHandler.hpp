#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::ButtonClick.
/// Supported classes: QAbstractButton (and subclasses) for QtWidgets;
/// QQuickAbstractButton for QtQuick.Controls.
class ButtonClickHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::Accessible;
    }
    bool isReady(QObject *target, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};
} // namespace qtiva::agent::playback::handlers
