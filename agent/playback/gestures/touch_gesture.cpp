#include "touch_gesture.hpp"

#include <QObject>
#include <QStyleHints>
#include <QThread>
#include <QWindow>
#include <QGuiApplication>
#include <QtTest/QTest>

#include <functional>

#include "gesture_target.hpp"
#include "playback/GuiBridge.hpp"
#include "utils/qt_compat.hpp"

namespace {
// One logical finger - a single touch point ID is enough for (double-)tap
constexpr int kTouchPointId = 0;

using namespace qtiva::agent::playback::gestures;

int doubleTapGapMs() noexcept
{
    int interval = -1;
    if (auto *hints = QGuiApplication::styleHints()) {
        interval = hints->mouseDoubleClickInterval();
    }
    return std::max(100, interval / 2);
}

void runSingleTapOperation(QObject *object, std::optional<QPoint> localPos, Inner &inner) noexcept
{
    using namespace qtiva::ipc::playback;
    auto resolution = resolveGestureTarget(object, localPos);
    if (!resolution.ok()) {
        inner.errorCode = resolution.errorCode;
        inner.objectClass = resolution.objectClass;
        inner.diagnostic = resolution.diagnostic;
        return;
    }

    auto projection = projectToWindow(resolution.target);
    if (!projection.ok()) {
        inner.errorCode = projection.errorCode;
        inner.diagnostic = projection.diagnostic;
        return;
    }

    auto *device = qtiva::agent::utils::playbackTouchDevice();
    if (device == nullptr) {
        inner.errorCode = Error::InternalError;
        inner.diagnostic = QStringLiteral("failed to obtain touch device");
        return;
    }

    // QTouchEventSequence auto-commits on destruction; the two temporaries
    // below send press and release as separate events
    QTest::touchEvent(projection.window, device)
        .press(kTouchPointId, projection.pos, projection.window);
    QTest::touchEvent(projection.window, device)
        .release(kTouchPointId, projection.pos, projection.window);
}
} // namespace

namespace qtiva::agent::playback::gestures {
GestureResult touchClick(GuiBridge *bridge, QObject *object, std::optional<QPoint> localPos,
                         int timeoutMs) noexcept
{
    return dispatch(bridge, timeoutMs, [object, localPos](Inner &inner) {
        runSingleTapOperation(object, localPos, inner);
    });
}

GestureResult touchDblClick(GuiBridge *bridge, QObject *object, std::optional<QPoint> localPos,
                            int timeoutMs) noexcept
{
    return dispatch(bridge, timeoutMs, [object, localPos](Inner &inner) {
        runSingleTapOperation(object, localPos, inner);
        if (!inner.ok()) {
            return;
        }
        // TODO:
        // QThread::sleep blocks the GUI thread for the gap. This is a
        // deliberate choice: calling QTest::qWait (which pumps events)
        // would let arbitrary queued events - including our own bridge
        // callbacks - execute re-entrantly inside this lambda. The
        // playback thread is already committed to this call, so pausing
        // the GUI briefly is acceptable. But this logic requires recheck.
        QThread::msleep(static_cast<unsigned long>(doubleTapGapMs()));
        runSingleTapOperation(object, localPos, inner);
    });
}
} // namespace qtiva::agent::playback::gestures
