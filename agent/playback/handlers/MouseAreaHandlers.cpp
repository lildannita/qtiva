#include "MouseAreaHandlers.hpp"

#include <QLatin1String>
#include <QObject>

#include "class_check.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
using namespace qtiva::agent::playback::handlers;
constexpr ClassList kMouseAreaClasses = { "QQuickMouseArea" };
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
    return gestures::mouseClick(ctx.guiBridge, *ctx.target, Qt::LeftButton, ctx.modifiers(),
                                std::nullopt, ctx.remainingMs());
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
    return gestures::mouseDblClick(ctx.guiBridge, *ctx.target, Qt::LeftButton, ctx.modifiers(),
                                   std::nullopt, ctx.remainingMs());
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
    return gestures::mousePressReleaseOutside(ctx.guiBridge, *ctx.target, Qt::LeftButton,
                                              ctx.modifiers(), std::nullopt, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// MouseAreaHoldHandler
// ---------------------------------------------------------------------------
bool MouseAreaHoldHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kMouseAreaClasses, *outcome);
}
ActionOutcome MouseAreaHoldHandler::perform(const ActionContext &ctx) noexcept
{
    return gestures::mouseHold(
        ctx.guiBridge, *ctx.target, Qt::LeftButton, Qt::NoModifier, std::nullopt,
        ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kHoldMs)).toInt(),
        ctx.remainingMs());
}
} // namespace qtiva::agent::playback::handlers
