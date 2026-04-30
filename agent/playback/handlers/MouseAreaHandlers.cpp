#include "MouseAreaHandlers.hpp"

#include <QObject>

#include "class_check.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
constexpr auto kMouseAreaClasses = { "QQuickMouseArea" };
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// MouseAreaClickHandler
// ---------------------------------------------------------------------------
bool MouseAreaClickHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kMouseAreaClasses, *outcome);
}
ActionOutcome MouseAreaClickHandler::perform(const ActionContext &ctx) noexcept
{
    return ActionOutcome(gestures::mouseClick(ctx.guiBridge, ctx.target, Qt::LeftButton,
                                              std::nullopt, ctx.guiTimeoutMs));
}

// ---------------------------------------------------------------------------
// MouseAreaDblClickHandler
// ---------------------------------------------------------------------------
bool MouseAreaDblClickHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kMouseAreaClasses, *outcome);
}
ActionOutcome MouseAreaDblClickHandler::perform(const ActionContext &ctx) noexcept
{
    return ActionOutcome(gestures::mouseDblClick(ctx.guiBridge, ctx.target, Qt::LeftButton,
                                                 std::nullopt, ctx.guiTimeoutMs));
}

// ---------------------------------------------------------------------------
// MouseAreaPressHandler
// ---------------------------------------------------------------------------
bool MouseAreaPressHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kMouseAreaClasses, *outcome);
}
ActionOutcome MouseAreaPressHandler::perform(const ActionContext &ctx) noexcept
{
    return ActionOutcome(gestures::mousePressReleaseOutside(
        ctx.guiBridge, ctx.target, Qt::LeftButton, std::nullopt, ctx.guiTimeoutMs));
}
} // namespace qtiva::agent::playback::handlers
