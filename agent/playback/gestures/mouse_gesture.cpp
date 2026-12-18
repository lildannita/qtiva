#include "mouse_gesture.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QThread>
#include <QWidget>
#include <QWindow>
#include <QtTest/QTest>

#include <algorithm>

#include "gesture_target.hpp"
#include "scroll_gesture.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace {
enum class MouseOperation {
    Click,
    DblClick,
    CancelledClick,
    Press,
    Release,
};

using namespace qtiva::agent::playback;

// Modifiers travel inside the mouse events only, no key press is sent for
// them. TODO: QtTest delivers widget events straight to the widget, so an AUT
// that reads QGuiApplication::keyboardModifiers() instead of the event does
// not see them there (QtQuick windows go through the platform layer and do).
void runMouseOperation(const MouseOperation op, QObject *object, Qt::MouseButton button,
                       Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos,
                       ActionOutcome &inner) noexcept
{
    auto resolution = gestures::resolveGestureTarget(object, localPos);
    if (!resolution.ok()) {
        inner.fromResolution(std::move(resolution));
        return;
    }

    const auto &target = resolution.target;

    switch (op) {
    case MouseOperation::Click:
        if (target.isWidgetValid()) {
            // TODO: a right click opens no context menu. QTest gives the events to the
            // widget itself, while QContextMenuEvent is made by the window layer of Qt
            // (QWidgetWindow) from a real press. Send the events through the QWindow, as
            // for Quick, or send the QContextMenuEvent after the click.
            // delay=-1 uses QTest's default which is appropriately short
            QTest::mouseClick(target.widget.data(), button, modifiers, target.localPos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mouseClick(target.window.data(), button, modifiers, target.localPos, -1);
            return;
        }
        break;
    case MouseOperation::DblClick:
        if (target.isWidgetValid()) {
            QTest::mouseClick(target.widget.data(), button, modifiers, target.localPos, -1);
            QTest::mouseDClick(target.widget.data(), button, modifiers, target.localPos, -1);
            QTest::mouseRelease(target.widget.data(), button, modifiers, target.localPos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mouseDClick(target.window.data(), button, modifiers, target.localPos, -1);
            return;
        }
        break;
    case MouseOperation::CancelledClick: {
        const QPoint outsidePos(target.localPos.x() + target.size.width() + 32,
                                target.localPos.y() + target.size.height() + 32);
        if (target.isWidgetValid()) {
            QTest::mousePress(target.widget.data(), button, modifiers, target.localPos, -1);
            QTest::mouseMove(target.widget.data(), outsidePos, -1);
            QTest::mouseRelease(target.widget.data(), button, modifiers, outsidePos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mousePress(target.window.data(), button, modifiers, target.localPos, -1);
            QTest::mouseMove(target.window.data(), outsidePos, -1);
            QTest::mouseRelease(target.window.data(), button, modifiers, outsidePos, -1);
            return;
        }
        break;
    }
    case MouseOperation::Press:
        if (target.isWidgetValid()) {
            QTest::mousePress(target.widget.data(), button, modifiers, target.localPos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mousePress(target.window.data(), button, modifiers, target.localPos, -1);
            return;
        }
        break;
    case MouseOperation::Release:
        if (target.isWidgetValid()) {
            QTest::mouseRelease(target.widget.data(), button, modifiers, target.localPos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mouseRelease(target.window.data(), button, modifiers, target.localPos, -1);
            return;
        }
        break;
    default:
        Q_UNREACHABLE();
    }
    inner.errorCode = qtiva::ipc::playback::Error::InternalError;
    inner.diagnostic = QStringLiteral("resolved target lost its widget/window");
}
} // namespace

namespace qtiva::agent::playback::gestures {
ActionOutcome mouseClick(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                         Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos,
                         int timeoutMs) noexcept
{
    return dispatchInSight(bridge, object, localPos, timeoutMs,
                           [object, button, modifiers, localPos](ActionOutcome &inner) {
                               runMouseOperation(MouseOperation::Click, object.get(), button,
                                                 modifiers, localPos, inner);
                           });
}

ActionOutcome mouseDblClick(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                            Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos,
                            int timeoutMs) noexcept
{
    return dispatchInSight(bridge, object, localPos, timeoutMs,
                           [object, button, modifiers, localPos](ActionOutcome &inner) {
                               runMouseOperation(MouseOperation::DblClick, object.get(), button,
                                                 modifiers, localPos, inner);
                           });
}

ActionOutcome mousePressReleaseOutside(GuiBridge *bridge, const LiveTarget &object,
                                       Qt::MouseButton button, Qt::KeyboardModifiers modifiers,
                                       std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatchInSight(bridge, object, localPos, timeoutMs,
                           [object, button, modifiers, localPos](ActionOutcome &inner) {
                               runMouseOperation(MouseOperation::CancelledClick, object.get(),
                                                 button, modifiers, localPos, inner);
                           });
}

ActionOutcome mouseHold(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                        Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos, int holdMs,
                        int timeoutMs) noexcept
{
    QElapsedTimer timer;
    timer.start();
    auto outcome = dispatchInSight(bridge, object, localPos, timeoutMs,
                                   [object, button, modifiers, localPos](ActionOutcome &inner) {
                                       runMouseOperation(MouseOperation::Press, object.get(),
                                                         button, modifiers, localPos, inner);
                                   });
    if (!outcome.ok()) {
        return outcome;
    }
    QElapsedTimer held;
    held.start();
    // The playback thread waits, the application runs its press-and-hold timers meanwhile
    QThread::msleep(static_cast<unsigned long>(holdMs));
    const auto leftMs = std::max(1, timeoutMs - static_cast<int>(timer.elapsed()));
    return ActionOutcome::dispatch(
        bridge, leftMs, [object, button, modifiers, localPos, held](ActionOutcome &inner) {
            // QTest stamps its mouse events with its own clock, a few ms apart. An item that
            // measures the hold by the stamps, the TapHandler of Qt 5, would take the hold
            // for a tap: the release carries the time held.
            QTest::lastMouseTimestamp += static_cast<int>(held.elapsed());
            runMouseOperation(MouseOperation::Release, object.get(), button, modifiers, localPos,
                              inner);
        });
}

void mouseClickNow(QObject *object, Qt::MouseButton button, Qt::KeyboardModifiers modifiers,
                   std::optional<QPoint> localPos, bool isDouble, ActionOutcome &inner) noexcept
{
    runMouseOperation(isDouble ? MouseOperation::DblClick : MouseOperation::Click, object, button,
                      modifiers, localPos, inner);
}

ActionOutcome wheelEvent(GuiBridge *bridge, const LiveTarget &object, QPoint pixelDelta,
                         QPoint angleDelta, Qt::KeyboardModifiers modifiers,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatchInSight(
        bridge, object, localPos, timeoutMs,
        [object, pixelDelta, angleDelta, modifiers, localPos](ActionOutcome &inner) {
            // QtTest has no wheel helper. We post a QWheelEvent directly to
            // the receiving QWidget / QWindow.
            auto resolution = resolveGestureTarget(object.get(), localPos);
            if (!resolution.ok()) {
                inner.errorCode = resolution.errorCode;
                inner.objectClass = resolution.objectClass;
                inner.diagnostic = resolution.diagnostic;
                return;
            }

            const auto &target = resolution.target;
            const QPointF posF(target.localPos);

            // globalPosition: a hardware wheel event carries screen coords too.
            // QWidget::mapToGlobal handles the widget-local case directly.
            // QQuickItem flow: target.localPos has already been mapToScene'd
            // by the resolver, i.e. it's window-local; map through the window.
            QPointF globalPosF = posF;
            if (target.isWidgetValid()) {
                globalPosF = target.widget->mapToGlobal(posF.toPoint());
            }
            else if (target.isWindowValid()) {
                globalPosF = target.window->mapToGlobal(posF.toPoint());
            }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            QWheelEvent event(posF, globalPosF, pixelDelta, angleDelta, Qt::NoButton, modifiers,
                              Qt::NoScrollPhase, /*inverted=*/false, Qt::MouseEventNotSynthesized);
#else
        QWheelEvent event(posF, globalPosF, pixelDelta, angleDelta,
                          /*qt4Delta=*/0, Qt::Vertical, Qt::NoButton, modifiers, Qt::NoScrollPhase,
                          Qt::MouseEventNotSynthesized);
#endif

            if (target.isWidgetValid()) {
                QCoreApplication::sendEvent(target.widget.data(), &event);
            }
            else if (target.isWindowValid()) {
                QCoreApplication::sendEvent(target.window.data(), &event);
            }
            else {
                inner.errorCode = qtiva::ipc::playback::Error::InternalError;
                inner.diagnostic = QStringLiteral("resolved target lost its widget/window");
            }
        });
}
} // namespace qtiva::agent::playback::gestures
