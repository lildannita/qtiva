#include "MouseHandlers.hpp"

#include <QObject>
#include <QPoint>

#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
// Pulls (button, x, y) out of the request payload. The daemon-side
// JsBridge has already validated their presence and types, so any failure
// here would indicate a wire-format anomaly, not a script error.
struct MouseParams {
    Qt::MouseButton button;
    std::optional<QPoint> pos;
};

MouseParams readMouseParams(const QJsonObject &params) noexcept
{
    using namespace qtiva::ipc::playback;
    MouseParams out;
    out.button = static_cast<Qt::MouseButton>(
        params.value(QLatin1String(key::kButton)).toInt(Qt::LeftButton));
    const auto xPresent = params.contains(QLatin1String(key::kX));
    const auto yPresent = params.contains(QLatin1String(key::kY));
    if (xPresent && yPresent) {
        out.pos = QPoint(params.value(QLatin1String(key::kX)).toInt(0),
                         params.value(QLatin1String(key::kY)).toInt(0));
    }
    return out;
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// MouseClickHandler
// ---------------------------------------------------------------------------
ActionOutcome MouseClickHandler::perform(const ActionContext &ctx) noexcept
{
    const auto p = readMouseParams(ctx.params);
    return gestures::mouseClick(ctx.guiBridge, *ctx.target, p.button, ctx.modifiers(), p.pos,
                                ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// MouseDblClickHandler
// ---------------------------------------------------------------------------
ActionOutcome MouseDblClickHandler::perform(const ActionContext &ctx) noexcept
{
    const auto p = readMouseParams(ctx.params);
    return gestures::mouseDblClick(ctx.guiBridge, *ctx.target, p.button, ctx.modifiers(), p.pos,
                                   ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// MouseHoldHandler
// ---------------------------------------------------------------------------
ActionOutcome MouseHoldHandler::perform(const ActionContext &ctx) noexcept
{
    const auto p = readMouseParams(ctx.params);
    return gestures::mouseHold(
        ctx.guiBridge, *ctx.target, p.button, Qt::NoModifier, p.pos,
        ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kHoldMs)).toInt(),
        ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// WheelEventHandler
// ---------------------------------------------------------------------------
ActionOutcome WheelEventHandler::perform(const ActionContext &ctx) noexcept
{
    using namespace qtiva::ipc::playback;
    const QPoint pixelDelta(ctx.params.value(QLatin1String(key::kDeltaX)).toInt(0),
                            ctx.params.value(QLatin1String(key::kDeltaY)).toInt(0));
    const QPoint angleDelta(ctx.params.value(QLatin1String(key::kAngleDeltaX)).toInt(0),
                            ctx.params.value(QLatin1String(key::kAngleDeltaY)).toInt(0));
    return gestures::wheelEvent(ctx.guiBridge, *ctx.target, pixelDelta, angleDelta, ctx.modifiers(),
                                std::nullopt, ctx.remainingMs());
}
} // namespace qtiva::agent::playback::handlers
