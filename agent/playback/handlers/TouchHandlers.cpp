#include "TouchHandlers.hpp"

#include <QLatin1String>
#include <QPoint>

#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/touch_gesture.hpp"

namespace {
// Reads optional x+y from params. The daemon-side JsBridge enforces the
// "both or neither" invariant before sending; here we just observe one of
// the two valid shapes.
std::optional<QPoint> readTouchPos(const QJsonObject &params) noexcept
{
    const auto xPresent = params.contains(QLatin1String(qtiva::ipc::playback::key::kX));
    const auto yPresent = params.contains(QLatin1String(qtiva::ipc::playback::key::kY));
    if (!xPresent || !yPresent) {
        return std::nullopt;
    }
    return QPoint(params.value(QLatin1String(qtiva::ipc::playback::key::kX)).toInt(0),
                  params.value(QLatin1String(qtiva::ipc::playback::key::kY)).toInt(0));
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// TouchClickHandler
// ---------------------------------------------------------------------------
ActionOutcome TouchClickHandler::perform(const ActionContext &ctx) noexcept
{
    const auto pos = readTouchPos(ctx.params);
    return gestures::touchClick(ctx.guiBridge, *ctx.target, pos, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// TouchDblClickHandler
// ---------------------------------------------------------------------------
ActionOutcome TouchDblClickHandler::perform(const ActionContext &ctx) noexcept
{
    const auto pos = readTouchPos(ctx.params);
    return gestures::touchDblClick(ctx.guiBridge, *ctx.target, pos, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// TouchHoldHandler
// ---------------------------------------------------------------------------
ActionOutcome TouchHoldHandler::perform(const ActionContext &ctx) noexcept
{
    const auto pos = readTouchPos(ctx.params);
    return gestures::touchHold(
        ctx.guiBridge, *ctx.target, pos,
        ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kHoldMs)).toInt(),
        ctx.remainingMs());
}
} // namespace qtiva::agent::playback::handlers
