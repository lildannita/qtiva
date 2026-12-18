#include "touch_gesture.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QStyleHints>
#include <QThread>
#include <QWindow>
#include <QGuiApplication>
#include <QtTest/QTest>

#include <functional>

#include "gesture_target.hpp"
#include "scroll_gesture.hpp"
#include "playback/GuiBridge.hpp"
#include "utils/qt_compat.hpp"

namespace {
// One logical finger - a single touch point ID is enough for (double-)tap
constexpr int kTouchPointId = 0;

using namespace qtiva::agent::playback;

int doubleTapGapMs() noexcept
{
    int interval = -1;
    if (auto *hints = QGuiApplication::styleHints()) {
        interval = hints->mouseDoubleClickInterval();
    }
    return std::max(100, interval / 2);
}

enum class TouchOperation {
    Tap,
    Press,
    Release,
};

void runTouchOperation(TouchOperation op, QObject *object, std::optional<QPoint> localPos,
                       ActionOutcome &inner) noexcept
{
    using namespace qtiva::ipc::playback;
    auto resolution = gestures::resolveGestureTarget(object, localPos);
    if (!resolution.ok()) {
        inner.fromResolution(std::move(resolution));
        return;
    }

    auto projection = projectToWindow(resolution.target);
    if (!projection.ok()) {
        inner.errorCode = projection.errorCode;
        inner.diagnostic = std::move(projection.diagnostic);
        return;
    }

    auto *device = qtiva::agent::utils::playbackTouchDevice();
    if (device == nullptr) {
        inner.errorCode = Error::InternalError;
        inner.diagnostic = QStringLiteral("failed to obtain touch device");
        return;
    }

    // QTouchEventSequence auto-commits on destruction: each temporary below
    // sends its own event
    switch (op) {
    case TouchOperation::Tap:
        QTest::touchEvent(projection.window, device)
            .press(kTouchPointId, projection.pos, projection.window);
        QTest::touchEvent(projection.window, device)
            .release(kTouchPointId, projection.pos, projection.window);
        return;
    case TouchOperation::Press:
        QTest::touchEvent(projection.window, device)
            .press(kTouchPointId, projection.pos, projection.window);
        return;
    case TouchOperation::Release:
        QTest::touchEvent(projection.window, device)
            .release(kTouchPointId, projection.pos, projection.window);
        return;
    }
    Q_UNREACHABLE();
}
} // namespace

namespace qtiva::agent::playback::gestures {
ActionOutcome touchClick(GuiBridge *bridge, const LiveTarget &object,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatchInSight(
        bridge, object, localPos, timeoutMs, [object, localPos](ActionOutcome &inner) {
            runTouchOperation(TouchOperation::Tap, object.get(), localPos, inner);
        });
}

ActionOutcome touchHold(GuiBridge *bridge, const LiveTarget &object, std::optional<QPoint> localPos,
                        int holdMs, int timeoutMs) noexcept
{
    QElapsedTimer timer;
    timer.start();
    auto outcome = dispatchInSight(
        bridge, object, localPos, timeoutMs, [object, localPos](ActionOutcome &inner) {
            runTouchOperation(TouchOperation::Press, object.get(), localPos, inner);
        });
    if (!outcome.ok()) {
        return outcome;
    }
    // The playback thread waits, the application runs its long-press timers meanwhile
    QThread::msleep(static_cast<unsigned long>(holdMs));
    const auto leftMs = std::max(1, timeoutMs - static_cast<int>(timer.elapsed()));
    return ActionOutcome::dispatch(bridge, leftMs, [object, localPos](ActionOutcome &inner) {
        runTouchOperation(TouchOperation::Release, object.get(), localPos, inner);
    });
}

ActionOutcome touchDblClick(GuiBridge *bridge, const LiveTarget &object,
                            std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return dispatchInSight(
        bridge, object, localPos, timeoutMs, [object, localPos](ActionOutcome &inner) {
            runTouchOperation(TouchOperation::Tap, object.get(), localPos, inner);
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
            runTouchOperation(TouchOperation::Tap, object.get(), localPos, inner);
        });
}
} // namespace qtiva::agent::playback::gestures
