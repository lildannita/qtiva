#include "ButtonHandlers.hpp"

#include <QCheckBox>
#include <QObject>
#include <QStringLiteral>
#include <QVariant>

#include "class_check.hpp"
#include "property_writer.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/GuiBridge.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
// All four button handlers accept the same two button base classes.
constexpr auto kButtonClasses = { "QAbstractButton", "QQuickAbstractButton" };

// QQuickCheckBox has a checkState property, QCheckBox only the getter
int readCheckState(const QObject *target) noexcept
{
    if (auto *box = qobject_cast<const QCheckBox *>(target)) {
        return box->checkState();
    }
    return target->property("checkState").toInt();
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// ButtonClickHandler
// ---------------------------------------------------------------------------
bool ButtonClickHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kButtonClasses, *outcome);
}
ActionOutcome ButtonClickHandler::perform(const ActionContext &ctx) noexcept
{
    return gestures::mouseClick(ctx.guiBridge, *ctx.target, Qt::LeftButton, ctx.modifiers(),
                                std::nullopt, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// ButtonDblClickHandler
// ---------------------------------------------------------------------------
bool ButtonDblClickHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kButtonClasses, *outcome);
}
ActionOutcome ButtonDblClickHandler::perform(const ActionContext &ctx) noexcept
{
    return gestures::mouseDblClick(ctx.guiBridge, *ctx.target, Qt::LeftButton, ctx.modifiers(),
                                   std::nullopt, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// ButtonPressHandler
// ---------------------------------------------------------------------------
bool ButtonPressHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kButtonClasses, *outcome);
}
ActionOutcome ButtonPressHandler::perform(const ActionContext &ctx) noexcept
{
    // press-on-target + release-outside
    return gestures::mousePressReleaseOutside(ctx.guiBridge, *ctx.target, Qt::LeftButton,
                                              ctx.modifiers(), std::nullopt, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// ButtonHoldHandler
// ---------------------------------------------------------------------------
bool ButtonHoldHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kButtonClasses, *outcome);
}
ActionOutcome ButtonHoldHandler::perform(const ActionContext &ctx) noexcept
{
    return gestures::mouseHold(
        ctx.guiBridge, *ctx.target, Qt::LeftButton, Qt::NoModifier, std::nullopt,
        ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kHoldMs)).toInt(),
        ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// CheckButtonHandler
// ---------------------------------------------------------------------------

bool CheckButtonHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kButtonClasses, *outcome)) {
        return false;
    }
    // Both QAbstractButton and QQuickAbstractButton expose a `checkable` bool.
    // A non-checkable button cannot reach the requested state by clicking,
    // so this is a hard error rather than a wait-and-retry.
    const auto checkable = target->property("checkable");
    if (!checkable.isValid() || !checkable.toBool()) {
        outcome->errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
        outcome->diagnostic = QStringLiteral("button is not checkable");
        return false;
    }
    // QCheckBox and QQuickCheckBox both expose `tristate`
    if (ctx.params.contains(QLatin1String(qtiva::ipc::playback::key::kCheckState))
        && !target->property("tristate").toBool()) {
        outcome->errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
        outcome->diagnostic = QStringLiteral("check state needs a tristate check box");
        return false;
    }
    return true;
}

ActionOutcome CheckButtonHandler::perform(const ActionContext &ctx) noexcept
{
    const auto liveTarget = *ctx.target;

    const auto stateParam = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kCheckState));
    if (!stateParam.isUndefined()) {
        // Click through the Unchecked -> PartiallyChecked -> Checked cycle, two clicks at most
        const auto desiredState = stateParam.toInt();
        for (int clicks = 0;; ++clicks) {
            int currentState = -1;
            ActionOutcome readOutcome;
            ctx.guiBridge->runInGuiThreadSync([liveTarget, &currentState, &readOutcome]() {
                auto *const target = liveTarget.get();
                if (target == nullptr) {
                    readOutcome.setTargetGone();
                    return;
                }
                currentState = readCheckState(target);
            });
            if (!readOutcome.ok() || currentState == desiredState) {
                return readOutcome;
            }
            if (clicks == 2) {
                ActionOutcome outcome;
                outcome.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
                outcome.diagnostic
                    = QStringLiteral("check state is %1 after two clicks, expected %2")
                          .arg(currentState)
                          .arg(desiredState);
                return outcome;
            }
            auto clickOutcome
                = gestures::mouseClick(ctx.guiBridge, *ctx.target, Qt::LeftButton, Qt::NoModifier,
                                       std::nullopt, ctx.remainingMs());
            if (!clickOutcome.ok()) {
                return clickOutcome;
            }
        }
    }
    const auto desired
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kChecked)).toBool();

    bool currentlyChecked = false;
    ActionOutcome readOutcome;
    ctx.guiBridge->runInGuiThreadSync([liveTarget, &currentlyChecked, &readOutcome]() {
        auto *const target = liveTarget.get();
        if (target == nullptr) {
            readOutcome.setTargetGone();
            return;
        }
        const auto v = target->property("checked");
        if (!v.isValid()) {
            readOutcome.errorCode = qtiva::ipc::playback::Error::InternalError;
            readOutcome.diagnostic = QStringLiteral("could not read 'checked' property");
            return;
        }
        currentlyChecked = v.toBool();
    });

    if (!readOutcome.ok()) {
        return readOutcome;
    }

    if (currentlyChecked == desired) {
        // Already in the desired state - silent success, no click
        return {};
    }

    return gestures::mouseClick(ctx.guiBridge, *ctx.target, Qt::LeftButton, Qt::NoModifier,
                                std::nullopt, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// SetDelayProgressHandler
// ---------------------------------------------------------------------------

bool SetDelayProgressHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, { "QQuickDelayButton" }, *outcome);
}

ActionOutcome SetDelayProgressHandler::perform(const ActionContext &ctx) noexcept
{
    const auto progress
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kProgress)).toDouble(-1.0);
    if (progress < 0.0 || progress > 1.0) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic = QStringLiteral("progress %1 is out of range [0.0, 1.0]").arg(progress);
        return outcome;
    }

    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(ctx.guiBridge, ctx.remainingMs(),
                                   [liveTarget, progress](ActionOutcome &inner) {
                                       auto *const target = liveTarget.get();
                                       if (target == nullptr) {
                                           inner.setTargetGone();
                                           return;
                                       }
                                       // TODO: needs long tap, not property setting
                                       writeQuickProperty(target, "progress", progress, inner);
                                   });
}
} // namespace qtiva::agent::playback::handlers
