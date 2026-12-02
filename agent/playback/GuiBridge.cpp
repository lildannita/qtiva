#include "GuiBridge.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QThread>
#include <QWidget>
#include <QWindow>
#include <memory>

namespace qtiva::agent::playback {
namespace {
    // Step of the polling loop while waiting for either the callback to finish or a modal snapshot
    // change.
    constexpr int kPollIntervalMs = 10;

    // Event delivering a function to run in the GUI thread.
    class FuncEvent final : public QEvent {
    public:
        FuncEvent(QEvent::Type type, std::function<void()> fn) noexcept
            : QEvent(type)
            , fn_(std::move(fn))
        {
        }
        void exec() noexcept
        {
            Q_ASSERT(fn_);
            if (fn_) {
                fn_();
            }
        }

    private:
        std::function<void()> fn_;
    };
} // namespace

GuiBridge::GuiBridge(QObject *parent) noexcept
    : QObject(parent)
    , eventType_(static_cast<QEvent::Type>(QEvent::registerEventType()))
{
}

void GuiBridge::customEvent(QEvent *event)
{
    if (event == nullptr || event->type() != eventType_) {
        return;
    }
    static_cast<FuncEvent *>(event)->exec();
}

void GuiBridge::postFunc(std::function<void()> f) noexcept
{
    QCoreApplication::postEvent(this, new FuncEvent(eventType_, std::move(f)));
}

void GuiBridge::runInGuiThreadSync(std::function<void()> f) noexcept
{
    Q_ASSERT_X(QThread::currentThread() != thread(), "GuiBridge::runInGuiThreadSync",
               "must not be called from the GUI thread");
    if (!f) {
        return;
    }

    // Shared semaphore so the lambda survives if this function returns
    // (it won't here, but keeping the shape uniform with runWithTimeout).
    auto done = std::make_shared<QSemaphore>(0);
    postFunc([f = std::move(f), done] {
        f();
        done->release();
    });
    done->acquire();
}

bool GuiBridge::tryRunInGuiThreadSync(std::function<void()> f, int timeoutMs) noexcept
{
    Q_ASSERT_X(QThread::currentThread() != thread(), "GuiBridge::tryRunInGuiThreadSync",
               "must not be called from the GUI thread");
    if (!f) {
        return true;
    }

    // Shared: the posted lambda outlives this call when the wait times out
    auto done = std::make_shared<QSemaphore>(0);
    postFunc([f = std::move(f), done] {
        f();
        done->release();
    });
    return done->tryAcquire(1, qMax(timeoutMs, 0));
}

GuiBridge::ModalSnapshot GuiBridge::captureSnapshot() noexcept
{
    ModalSnapshot snap;
    // activeModalWidget / activePopupWidget require QApplication; on pure
    // Quick apps QApplication == QGuiApplication subclass, so qobject_cast
    // gates the widget-only APIs
    auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
    if (app != nullptr) {
        snap.modalWidget = QApplication::activeModalWidget();
        snap.popupWidget = QApplication::activePopupWidget();
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    snap.modalWindow = QGuiApplication::modalWindow();
#endif
    return snap;
}

GuiBridge::Outcome GuiBridge::runInGuiThreadSyncWithTimeout(std::function<void()> f,
                                                            int timeoutMs) noexcept
{
    Q_ASSERT_X(QThread::currentThread() != thread(), "GuiBridge::runInGuiThreadSyncWithTimeout",
               "must not be called from the GUI thread");
    if (!f) {
        return Outcome::Completed;
    }
    if (timeoutMs <= 0) {
        timeoutMs = 1;
    }

    // Phase 1: capture the "before" modal snapshot in the GUI thread.
    ModalSnapshot before;
    runInGuiThreadSync([&before] { before = captureSnapshot(); });

    // Phase 2: post the user callback plus a sync marker.
    //
    // `done` is released after f() returns. `started` is released once the
    // sync marker event begins running (which is strictly after the user
    // callback starts - Qt posts events FIFO to a single receiver). That
    // gives us a guarantee: by the time `started` is acquired by the
    // playback thread, the GUI thread is either still inside f() (f is
    // slow / opened a nested loop) or has already returned from it.
    auto done = std::make_shared<QSemaphore>(0);
    auto started = std::make_shared<QSemaphore>(0);

    postFunc([f = std::move(f), done] {
        f();
        done->release();
    });
    postFunc([started] { started->release(); });

    // Wait for the sync marker. If the GUI thread is healthy and our user
    // callback is fast, this is near-instant. If f is slow or opened a
    // nested loop, the marker event queues up behind whatever the nested
    // loop is doing - QCoreApplication in a nested loop still dispatches
    // posted events of this type, so the marker WILL eventually run,
    // possibly after f completes inside the nested loop.
    //
    // Bounded wait for the marker so we don't hang if the GUI thread is
    // truly dead. The bound here is the overall timeoutMs - once we give
    // up, we fall through to snapshot comparison and return.
    QDeadlineTimer deadline(timeoutMs);
    const int markerSliceMs = qMax(1, qMin(timeoutMs, 50));
    while (!deadline.hasExpired()) {
        if (started->tryAcquire(1, markerSliceMs)) {
            break;
        }
    }

    // Phase 3: poll. Either f() completes (-> Completed), or the modal
    // snapshot changes (-> EnteredNestedLoop), or we time out.
    while (!deadline.hasExpired()) {
        if (done->tryAcquire(1, kPollIntervalMs)) {
            return Outcome::Completed;
        }
        ModalSnapshot now;
        runInGuiThreadSync([&now] { now = captureSnapshot(); });
        if (now != before) {
            // A new dialog / popup / window has taken over the GUI thread.
            // The user callback is likely stuck inside its nested loop.
            // Returning lets the playback thread issue the next command
            // (which will be dispatched in that nested loop).
            return Outcome::EnteredNestedLoop;
        }
    }

    // Last chance: maybe it finished just as the deadline passed
    if (done->tryAcquire(1, 0)) {
        return Outcome::Completed;
    }

    return Outcome::TimedOut;
}
} // namespace qtiva::agent::playback
