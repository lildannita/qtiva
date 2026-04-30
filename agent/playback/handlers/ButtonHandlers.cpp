#include "ButtonHandlers.hpp"

#include <QObject>
#include <QStringLiteral>
#include <QVariant>

#include "class_check.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/GuiBridge.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
// All four button handlers accept the same two button base classes.
constexpr auto kButtonClasses = { "QAbstractButton", "QQuickAbstractButton" };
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
    return ActionOutcome(gestures::mouseClick(ctx.guiBridge, ctx.target, Qt::LeftButton,
                                              std::nullopt, ctx.guiTimeoutMs));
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
    return ActionOutcome(gestures::mouseDblClick(ctx.guiBridge, ctx.target, Qt::LeftButton,
                                                 std::nullopt, ctx.guiTimeoutMs));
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
    return ActionOutcome(gestures::mousePressReleaseOutside(
        ctx.guiBridge, ctx.target, Qt::LeftButton, std::nullopt, ctx.guiTimeoutMs));
}

// ---------------------------------------------------------------------------
// CheckButtonHandler
// ---------------------------------------------------------------------------

bool CheckButtonHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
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
    return true;
}

ActionOutcome CheckButtonHandler::perform(const ActionContext &ctx) noexcept
{
    auto *target = ctx.target;
    const auto desired
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kChecked)).toBool();

    bool currentlyChecked = false;
    bool readOk = false;
    ctx.guiBridge->runInGuiThreadSync([target, &currentlyChecked, &readOk]() {
        const auto v = target->property("checked");
        if (v.isValid()) {
            currentlyChecked = v.toBool();
            readOk = true;
        }
    });

    if (!readOk) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
        outcome.diagnostic = QStringLiteral("could not read 'checked' property");
        return outcome;
    }

    if (currentlyChecked == desired) {
        // Already in the desired state - silent success, no click
        return {};
    }

    return ActionOutcome(gestures::mouseClick(ctx.guiBridge, ctx.target, Qt::LeftButton,
                                              std::nullopt, ctx.guiTimeoutMs));
}
} // namespace qtiva::agent::playback::handlers
