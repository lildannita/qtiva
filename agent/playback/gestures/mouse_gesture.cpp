#include "mouse_gesture.hpp"

#include <QObject>
#include <QWidget>
#include <QWindow>
#include <QtTest/QTest>

#include "common/ipc_playback_protocol.hpp"

namespace {
enum class MouseOperation {
    Click,
    DblClick,
    CancelledClick,
};

using namespace qtiva::agent::playback::gestures;

void runMouseOperation(const MouseOperation op, QObject *object, Qt::MouseButton button,
                       std::optional<QPoint> localPos, Inner &inner) noexcept
{
    auto resolution = resolveGestureTarget(object, localPos);
    if (!resolution.ok()) {
        inner.errorCode = resolution.errorCode;
        inner.objectClass = resolution.objectClass;
        inner.diagnostic = resolution.diagnostic;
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
            QTest::mouseMove(target.widget.data(), outsidePos, -1);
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
GestureResult mouseClick(GuiBridge *bridge, QObject *object, Qt::MouseButton button,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatch(bridge, timeoutMs, [object, button, localPos](Inner &inner) {
        runMouseOperation(MouseOperation::Click, object, button, localPos, inner);
    });
}

GestureResult mouseDblClick(GuiBridge *bridge, QObject *object, Qt::MouseButton button,
                            std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatch(bridge, timeoutMs, [object, button, localPos](Inner &inner) {
        runMouseOperation(MouseOperation::DblClick, object, button, localPos, inner);
    });
}

GestureResult mousePressReleaseOutside(GuiBridge *bridge, QObject *object, Qt::MouseButton button,
                                       std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatch(bridge, timeoutMs, [object, button, localPos](Inner &inner) {
        runMouseOperation(MouseOperation::CancelledClick, object, button, localPos, inner);
    });
}
} // namespace qtiva::agent::playback::gestures
