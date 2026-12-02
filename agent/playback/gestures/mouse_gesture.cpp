#include "mouse_gesture.hpp"

#include <QObject>
#include <QWidget>
#include <QWindow>
#include <QtTest/QTest>

#include "gesture_target.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace {
enum class MouseOperation {
    Click,
    DblClick,
    CancelledClick,
};

using namespace qtiva::agent::playback;

void runMouseOperation(const MouseOperation op, QObject *object, Qt::MouseButton button,
                       std::optional<QPoint> localPos, ActionOutcome &inner) noexcept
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
            // delay=-1 uses QTest's default which is appropriately short
            QTest::mouseClick(target.widget.data(), button, Qt::NoModifier, target.localPos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mouseClick(target.window.data(), button, Qt::NoModifier, target.localPos, -1);
            return;
        }
        break;
    case MouseOperation::DblClick:
        if (target.isWidgetValid()) {
            QTest::mouseDClick(target.widget.data(), button, Qt::NoModifier, target.localPos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mouseDClick(target.window.data(), button, Qt::NoModifier, target.localPos, -1);
            return;
        }
        break;
    case MouseOperation::CancelledClick: {
        const QPoint outsidePos(target.localPos.x() + target.size.width() + 32,
                                target.localPos.y() + target.size.height() + 32);
        if (target.isWidgetValid()) {
            QTest::mousePress(target.widget.data(), button, Qt::NoModifier, target.localPos, -1);
            QTest::mouseMove(target.widget.data(), outsidePos, -1);
            QTest::mouseRelease(target.widget.data(), button, Qt::NoModifier, outsidePos, -1);
            return;
        }
        else if (target.isWindowValid()) {
            QTest::mousePress(target.window.data(), button, Qt::NoModifier, target.localPos, -1);
            QTest::mouseMove(target.window.data(), outsidePos, -1);
            QTest::mouseRelease(target.window.data(), button, Qt::NoModifier, outsidePos, -1);
            return;
        }
        break;
    }
    default:
        Q_UNREACHABLE();
    }
    inner.errorCode = qtiva::ipc::playback::Error::InternalError;
    inner.diagnostic = QStringLiteral("resolved target lost its widget/window");
}
} // namespace

namespace qtiva::agent::playback::gestures {
ActionOutcome mouseClick(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(
        bridge, timeoutMs, [object, button, localPos](ActionOutcome &inner) {
            runMouseOperation(MouseOperation::Click, object.get(), button, localPos, inner);
        });
}

ActionOutcome mouseDblClick(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                            std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(
        bridge, timeoutMs, [object, button, localPos](ActionOutcome &inner) {
            runMouseOperation(MouseOperation::DblClick, object.get(), button, localPos, inner);
        });
}

ActionOutcome mousePressReleaseOutside(GuiBridge *bridge, const LiveTarget &object,
                                       Qt::MouseButton button, std::optional<QPoint> localPos,
                                       int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(bridge, timeoutMs,
                                   [object, button, localPos](ActionOutcome &inner) {
                                       runMouseOperation(MouseOperation::CancelledClick,
                                                         object.get(), button, localPos, inner);
                                   });
}

ActionOutcome wheelEvent(GuiBridge *bridge, const LiveTarget &object, QPoint pixelDelta,
                         QPoint angleDelta, std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(
        bridge, timeoutMs, [object, pixelDelta, angleDelta, localPos](ActionOutcome &inner) {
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
            QWheelEvent event(posF, globalPosF, pixelDelta, angleDelta, Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, /*inverted=*/false,
                              Qt::MouseEventNotSynthesized);
#else
            QWheelEvent event(posF, globalPosF, pixelDelta, angleDelta,
                              /*qt4Delta=*/0, Qt::Vertical, Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, Qt::MouseEventNotSynthesized);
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
