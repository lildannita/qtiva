#pragma once

#include "ActionHandler.hpp"

namespace qtiva::agent::playback::handlers {
/// Maps to Command::GetProperty.
class GetPropertyHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::GetAppEnv.
class GetAppEnvHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::None;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::AppLocale.
class AppLocaleHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::None;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::AppTranslate.
class AppTranslateHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::None;
    }
    ActionOutcome perform(const ActionContext &ctx) noexcept override;
};

/// Maps to Command::Verify.
class VerifyHandler final : public ActionHandler {
public:
    ConditionKind conditionKind() const noexcept override
    {
        return ConditionKind::CreatedOnly;
    }
    bool isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept override;
    ActionOutcome perform(const ActionContext &ctx) noexcept override
    {
        Q_UNUSED(ctx);
        // isReady returned true => the property already matched
        return {};
    }
};
} // namespace qtiva::agent::playback::handlers
