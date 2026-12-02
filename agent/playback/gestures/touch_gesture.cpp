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

using namespace qtiva::agent::playback;

int doubleTapGapMs() noexcept
{
    int interval = -1;
    if (auto *hints = QGuiApplication::styleHints()) {
        interval = hints->mouseDoubleClickInterval();
    }
    return std::max(100, interval / 2);
}

void runSingleTapOperation(QObject *object, std::optional<QPoint> localPos,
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

    // QTouchEventSequence auto-commits on destruction; the two temporaries
    // below send press and release as separate events
    QTest::touchEvent(projection.window, device)
        .press(kTouchPointId, projection.pos, projection.window);
    QTest::touchEvent(projection.window, device)
        .release(kTouchPointId, projection.pos, projection.window);
}
} // namespace

namespace qtiva::agent::playback::gestures {
ActionOutcome touchClick(GuiBridge *bridge, const LiveTarget &object,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(bridge, timeoutMs, [object, localPos](ActionOutcome &inner) {
        runSingleTapOperation(object.get(), localPos, inner);
    });
}

ActionOutcome touchDblClick(GuiBridge *bridge, const LiveTarget &object,
                            std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(bridge, timeoutMs, [object, localPos](ActionOutcome &inner) {
        runSingleTapOperation(object.get(), localPos, inner);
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
        runSingleTapOperation(object.get(), localPos, inner);
    });
}
} // namespace qtiva::agent::playback::gestures
