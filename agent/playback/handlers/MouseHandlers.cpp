#include "MouseHandlers.hpp"

#include <QGuiApplication>
#include <QObject>
#include <QPoint>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStyleHints>
#include <QtTest/QTest>

#include <algorithm>

#include "class_check.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/mouse_gesture.hpp"
#include "utils/quick_popups.hpp"

namespace {
using namespace qtiva::agent;
bool takesClickAt(const QQuickItem *item, const QPointF &scenePos, Qt::MouseButton button) noexcept
{
    if (!item->isVisible() || !item->isEnabled() || item->inherits("QQuickOverlay")) {
        return false;
    }
    // A child may lie outside its parent
    const auto children = item->childItems();
    if (std::any_of(children.cbegin(), children.cend(),
                    [&scenePos, button](const QQuickItem *child) {
                        return takesClickAt(child, scenePos, button);
                    })) {
        return true;
    }
    if (!item->contains(item->mapFromScene(scenePos)) || utils::ignoresStillClick(item)) {
        return false;
    }
    if ((item->acceptedMouseButtons() & button) != 0) {
        return true;
    }
    const auto handlers = item->findChildren<QObject *>(QString(), Qt::FindDirectChildrenOnly);
    return std::any_of(handlers.cbegin(), handlers.cend(), [](const QObject *child) {
        return child->inherits("QQuickPointerHandler");
    });
}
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
// ClickOutsideHandler
// ---------------------------------------------------------------------------
bool ClickOutsideHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, { "QQuickPopup" }, *outcome)) {
        return false;
    }
    // A person clicks past a popup once it has come in, not while it slides in
    return target->property("opened").toBool();
}

// A person clicks past a popup at an empty place: outside every popup, on no item that would take
// the click (past a non-modal popup the click goes on to the items under it). The window is
// scanned from its top left corner, away from its edges where a press may start a drag.
ActionOutcome ClickOutsideHandler::perform(const ActionContext &ctx) noexcept
{
    using qtiva::ipc::playback::Error;
    const auto button = static_cast<Qt::MouseButton>(
        ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kButton)).toInt(Qt::LeftButton));
    const auto target = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [target, button](ActionOutcome &inner) {
            auto *popup = target.get();
            if (popup == nullptr) {
                inner.setTargetGone();
                return;
            }
            const auto popupChildren
                = popup->findChildren<QQuickItem *>(QString(), Qt::FindDirectChildrenOnly);
            const auto popupItemIt = std::find_if(
                popupChildren.cbegin(), popupChildren.cend(),
                [](const QQuickItem *child) { return child->inherits("QQuickPopupItem"); });
            Q_ASSERT_X(popupItemIt != popupChildren.cend(), "ClickOutsideHandler::perform",
                       "a QQuickPopup without its popup item");
            if (popupItemIt == popupChildren.cend()) {
                inner.errorCode = Error::InternalError;
                inner.diagnostic = QStringLiteral("the popup has no popup item");
                return;
            }
            auto *overlay = (*popupItemIt)->parentItem();
            auto *window = overlay != nullptr ? overlay->window() : nullptr;
            if (window == nullptr || !overlay->inherits("QQuickOverlay")) {
                inner.errorCode = Error::ObjectNotInteractable;
                inner.diagnostic
                    = QStringLiteral("the popup is not shown in the overlay of a window");
                return;
            }

            const auto popupItems = utils::visiblePopupItems(overlay);
            const auto isFree = [&popupItems, window, button](const QPointF &scenePos) {
                const auto inPopup
                    = std::any_of(popupItems.cbegin(), popupItems.cend(), [&scenePos](auto *item) {
                          return item->contains(item->mapFromScene(scenePos));
                      });
                return !inPopup && !takesClickAt(window->contentItem(), scenePos, button);
            };

            constexpr int kStep = 8;
            const auto margin = 2 * QGuiApplication::styleHints()->startDragDistance();
            for (int y = margin; y < window->height() - margin; y += kStep) {
                for (int x = margin; x < window->width() - margin; x += kStep) {
                    const QPoint pos(x, y);
                    if (isFree(pos)) {
                        QTest::mouseClick(window, button, Qt::NoModifier, pos, -1);
                        return;
                    }
                }
            }
            inner.errorCode = Error::ObjectNotInteractable;
            inner.diagnostic = QStringLiteral("no point past the popup");
        });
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
