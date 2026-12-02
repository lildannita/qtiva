#pragma once

#include <QEvent>
#include <QObject>
#include <QSemaphore>

#include <functional>

namespace qtiva::agent::playback {
/// Helper for the playback worker thread to invoke code on the AUT's GUI
/// thread synchronously. Lives on the GUI thread; its public methods are
/// called from the playback thread.
///
/// All methods must be called from a thread OTHER than the GUI thread.
/// Calling them from the GUI thread will lead to deadlock.
class GuiBridge final : public QObject {
    Q_OBJECT
public:
    enum class Outcome {
        /// Callback ran to completion in the GUI thread normally.
        Completed,
        /// A new modal dialog / popup / window appeared during the call.
        /// The callback may still be executing inside a nested event loop;
        /// we return early so the playback thread can keep issuing commands
        /// (e.g. to click a button on the new dialog).
        EnteredNestedLoop,
        /// The GUI thread neither finished the callback nor entered a new
        /// nested loop within the timeout. This is genuinely unexpected.
        TimedOut,
    };

    explicit GuiBridge(QObject *parent = nullptr) noexcept;

    /// Blocks until `f` finishes in the GUI thread. No timeout, no modal
    /// detection - use only for fast, self-contained operations.
    void runInGuiThreadSync(std::function<void()> f) noexcept;

    /// Like runInGuiThreadSync(), but waits at most timeoutMs. Returns
    /// false if `f` has not finished by then. `f` is not cancelled - it
    /// may still start or still be running after this returns, so it must
    /// own everything it touches.
    bool tryRunInGuiThreadSync(std::function<void()> f, int timeoutMs) noexcept;

    /// Blocks until `f` finishes, or a new modal loop is detected, or
    /// timeoutMs elapses.
    Outcome runInGuiThreadSyncWithTimeout(std::function<void()> f, int timeoutMs) noexcept;

protected:
    void customEvent(QEvent *event) override;

private:
    QEvent::Type eventType_;

    /// Snapshot of "what modal-ish thing is active in the GUI right now".
    /// A change between before/after the callback means the callback (or
    /// something it triggered) opened a dialog / popup.
    struct ModalSnapshot {
        /// QWidget* and QWindow* kept as raw - they're only compared by
        /// pointer identity, never dereferenced. Capturing them as QPointer
        /// would require a GUI-thread read of their metaObject; we only
        /// want a pointer snapshot.
        void *modalWidget = nullptr;
        void *popupWidget = nullptr;
        void *modalWindow = nullptr;

        bool operator==(const ModalSnapshot &other) const noexcept
        {
            return modalWidget == other.modalWidget && popupWidget == other.popupWidget
                   && modalWindow == other.modalWindow;
        }
        bool operator!=(const ModalSnapshot &other) const noexcept
        {
            return !(*this == other);
        }
    };

    static ModalSnapshot captureSnapshot() noexcept; /// GUI thread only!

    void postFunc(std::function<void()> f) noexcept;
};
} // namespace qtiva::agent::playback
