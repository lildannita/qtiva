#include "gesture_target.hpp"

#include <QObject>
#include <QPointF>
#include <QQuickItem>
#include <QQuickWindow>
#include <QCheckBox>
#include <QRadioButton>
#include <QRectF>
#include <QStringLiteral>
#include <QStyle>
#include <QStyleOption>
#include <QWidget>
#include <QWindow>

#include "scroll_gesture.hpp"

namespace {
// An event goes to a whole pixel. The left and top edges of `rect` are in it, the right and
// bottom edges are where what lies past it starts: QQuickItem::contains() and QRect take the
// same rule, so a scroll bar on any side gets the presses on its own edges and none past them
bool containsEventPoint(const QRectF &rect, const QPoint &point) noexcept
{
    return point.x() >= rect.left() && point.x() < rect.right() && point.y() >= rect.top()
           && point.y() < rect.bottom();
}

// Common "object -> (widget) OR (QQuickItem + window)" classification
void classifyTarget(QObject *object,
                    qtiva::agent::playback::gestures::TargetResolutionBase &resolution,
                    qtiva::agent::playback::gestures::ResolvedTargetBase &target)
{
    if (object == nullptr) {
        // Gestures get their target as a LiveTarget, which never starts out
        // null, so null here means the object did not live to see the gesture
        resolution.errorCode = qtiva::ipc::playback::Error::ObjectNotFound;
        resolution.diagnostic = QStringLiteral("target was destroyed before the action could run");
        return;
    }
    target.object = object;

    if (auto *widget = qobject_cast<QWidget *>(object)) {
        target.isWidget = true;
        target.widget = widget;
        return;
    }

    // TODO: maybe better `if inherits("QQuickItem") + static_cast<QQuickItem *>`?
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        target.isWidget = false;
        target.quickItem = item;
        // Window may legitimately be null while the item is detached from
        // the scene. Don't error here - hand the missing-window case off
        // to the caller, who decides whether to insist on visibility.
        target.window = item->window();
        return;
    }

    resolution.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
    resolution.objectClass = QString::fromUtf8(object->metaObject()->className());
}

std::optional<QPoint> hitSafeWidgetCentre(QWidget *widget) noexcept
{
    if (auto *radio = qobject_cast<QRadioButton *>(widget)) {
        QStyleOptionButton opt;
        opt.initFrom(radio);
        opt.text = radio->text();
        opt.icon = radio->icon();
        opt.iconSize = radio->iconSize();
        const auto rect
            = radio->style()->subElementRect(QStyle::SE_RadioButtonClickRect, &opt, radio);
        if (!rect.isEmpty()) {
            return rect.center();
        }
    }
    else if (auto *check = qobject_cast<QCheckBox *>(widget)) {
        QStyleOptionButton opt;
        opt.initFrom(check);
        opt.text = check->text();
        opt.icon = check->icon();
        opt.iconSize = check->iconSize();
        const auto rect = check->style()->subElementRect(QStyle::SE_CheckBoxClickRect, &opt, check);
        if (!rect.isEmpty()) {
            return rect.center();
        }
    }
    return std::nullopt;
}
} // namespace

namespace qtiva::agent::playback::gestures {
bool ResolvedTargetBase::isWidgetValid() const noexcept
{
    return isWidget && !widget.isNull();
}

bool ResolvedTargetBase::isWindowValid() const noexcept
{
    return !isWidget && !window.isNull();
}

TargetResolution resolveGestureTarget(QObject *object, std::optional<QPoint> explicitLocal) noexcept
{
    TargetResolution out;
    classifyTarget(object, out, out.target);
    if (!out.ok()) {
        return out;
    }

    // Target is widget
    if (out.target.isWidget) {
        auto *widget = out.target.widget.data();
        auto *top = widget->window();
        if (top == nullptr || !top->isVisible()) {
            // The window not being shown is a transient state - caller
            // (dispatcher) will keep polling. Use ObjectNotInteractable
            // as the precondition flag without a missingProperty;
            // this distinguishes structural ("missing 'visible'") from
            // runtime ("currently not visible") cases.
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            return out;
        }
        const auto width = widget->width();
        const auto height = widget->height();
        if (width <= 0 || height <= 0) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            return out;
        }
        out.target.size = QSize(width, height);
        if (explicitLocal.has_value()) {
            out.target.localPos = *explicitLocal;
        }
        else if (auto hitSafe = hitSafeWidgetCentre(widget); hitSafe.has_value()) {
            out.target.localPos = *hitSafe;
        }
        else {
            out.target.localPos = QPoint(width / 2, height / 2);
        }
        if (!containsEventPoint(sightRect(widget), widget->mapTo(top, out.target.localPos))) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            out.diagnostic = QStringLiteral("the point to act on is out of sight");
            out.outOfSight = true;
            return out;
        }
    }
    // Target is item
    else {
        auto *win = out.target.window.data();
        if (win == nullptr || !win->isVisible()) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            return out;
        }

        auto *item = out.target.quickItem.data();
        const auto rect = item->boundingRect();
        if (rect.width() <= 0.0 || rect.height() <= 0.0) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            return out;
        }
        // Centre of the item in item-local coords, unless the caller
        // specified an explicit offset. Then translate to window-local.
        const auto itemCenter = explicitLocal.has_value()
                                    ? QPointF(*explicitLocal)
                                    : QPointF(rect.width() / 2.0, rect.height() / 2.0);
        const auto scenePos = item->mapToScene(itemCenter);
        if (!containsEventPoint(sightRect(item), scenePos.toPoint())) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            out.diagnostic = QStringLiteral("the point to act on is out of sight");
            out.outOfSight = true;
            return out;
        }
        out.target.size = rect.size().toSize();
        out.target.localPos = scenePos.toPoint();
    }

    return out;
}

KbdTargetResolution resolveKbdTarget(QObject *object) noexcept
{
    KbdTargetResolution out;
    classifyTarget(object, out, out.target);
    if (!out.ok()) {
        return out;
    }

    // Keyboard precondition: the target's window must be realised and
    // visible. We deliberately skip the size > 0 check that the mouse
    // resolver enforces - keyboard input doesn't depend on a hit area.

    // Check for widget target
    if (out.target.isWidget) {
        auto *top = out.target.widget->window();
        if (top == nullptr || !top->isVisible()) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
        }
    }
    // Check for item target
    else if (out.target.window.isNull() || !out.target.window->isVisible()) {
        out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
    }

    return out;
}

WindowProjection projectToWindow(const ResolvedTarget &target) noexcept
{
    WindowProjection out;

    if (target.isWidget) {
        if (target.widget.isNull()) {
            out.errorCode = qtiva::ipc::playback::Error::InternalError;
            out.diagnostic = QStringLiteral("widget target became null before projection");
            return out;
        }

        QWidget *top = target.widget->window();
        if (top == nullptr) {
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            return out;
        }
        QWindow *handle = top->windowHandle();
        if (handle == nullptr) {
            // Child widgets without a native handle cannot receive touch
            // events directly, so the caller should fall back to a mouse
            // gesture, or the test author must target a widget whose
            // window is realised (e.g. after show())
            out.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            return out;
        }
        out.window = handle;
        // Top-level QWidget coordinates align with its QWindow origin
        // (client area of the native window)
        out.pos = target.widget->mapTo(top, target.localPos);
        return out;
    }

    // Quick variant - already in window-local coords
    if (target.window.isNull()) {
        out.errorCode = qtiva::ipc::playback::Error::InternalError;
        out.diagnostic = QStringLiteral("window target became null before projection");
        return out;
    }
    out.window = target.window.data();
    out.pos = target.localPos;
    return out;
}
} // namespace qtiva::agent::playback::gestures
