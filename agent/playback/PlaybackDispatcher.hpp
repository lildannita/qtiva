#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <optional>
#include <unordered_map>
#include <vector>

#include "common/ipc_playback_protocol.hpp"
#include "handlers/ActionHandler.hpp"
#include "handlers/view_cell.hpp"

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace qtiva::agent::playback {
class GuiBridge;
class ModelWatcher;

class PlaybackDispatcher final : public QObject {
    Q_OBJECT
public:
    explicit PlaybackDispatcher(GuiBridge *guiBridge, QObject *parent = nullptr) noexcept;
    ~PlaybackDispatcher() noexcept override;

signals:
    void resultReady(const QJsonObject &payload);

public slots:
    // Invoked on the playback thread (IpcClient is on the same thread)
    void handleRequest(const QJsonObject &msg) noexcept;

    // Invoked on the GUI thread via Qt::DirectConnection
    void registerObject(QObject *object) noexcept;
    void updateObject(QObject *object) noexcept;
    void removeObject(QObject *object) noexcept;

    // Invoked on the playback thread when the IPC link is lost or the AUT exits
    void cancelAllPending() noexcept;

private slots:
    void pollTick() noexcept;

private:
    struct PendingRequest {
        QString requestId;
        qtiva::ipc::playback::Command command = qtiva::ipc::playback::Command::Unknown;
        QString targetPath;
        QJsonObject delegateQuery;
        quint64 delegateKey = 0;
        QJsonObject params;
        int timeoutMs = 0;
        // Monotonic: a wall-clock change during the wait must not shorten or
        // stretch it
        QElapsedTimer started;
        // Weak observer of the registered handler. Handlers are owned
        // by the dispatcher's handlers map for the dispatcher's entire
        // lifetime, so a raw pointer is safe here.
        handlers::ActionHandler *handler = nullptr;
        // Most recent "not ready, here's why" outcome from the handler's isReady
        ActionOutcome lastSoftOutcome;
    };

    enum class AttemptKind {
        /// Couldn't even start - no object at the target path, condition
        /// not met, or the GUI thread did not answer. Keep waiting until
        /// timeout.
        KeepWaiting,
        /// Request finished (successfully or with an error) - emit the
        /// result, drop the pending.
        Finalized,
    };

    enum class Readiness { Ready, NotReady, HardError };

    GuiBridge *guiBridge_ = nullptr;
    QTimer *pollTimer_ = nullptr;
    // Owned, on the GUI thread, unlike the dispatcher
    ModelWatcher *modelWatcher_ = nullptr;

    // Raw pointers (not unique_ptr) because Qt 5's QHash::insert takes
    // its value by const-reference and copies it, which is incompatible
    // with move-only types. The dispatcher owns these - qDeleteAll is
    // run in the destructor.
    QHash<qtiva::ipc::playback::Command, handlers::ActionHandler *> handlers_;

    // Objects the Agent has announced and not yet reported destroyed.
    // An object under construction gets here only after the Agent's
    // deferred creation step, so a path never resolves to a half-built
    // object. No paths are stored: a path depends on the names and the
    // order of siblings, which change without any notification, so it is
    // resolved against the live tree on every lookup (see resolveTarget).
    //
    // Touched on the GUI thread only - by the three slots above and by
    // resolveTarget() - hence no lock.
    struct TrackedObject {
        // Dereferenced instead of the raw key: an object moved to another
        // thread is destroyed there and reported here with a delay
        QPointer<QObject> guard;
        bool rootCandidate = false;
    };
    QHash<QObject *, TrackedObject> trackedObjects_;
    // Tracked objects seen without a QObject parent, oldest first. Path
    // resolution starts from these; whether an entry is still a root is
    // rechecked on every lookup.
    QList<QObject *> rootCandidates_;

    // Delegates found, by the key it gave the script. The key names the row,
    // not the delegate: a view destroys the delegates that leave sight, and
    // gives a reused one to another row. Keys are never reused.
    // GUI thread only, as the tracked objects.
    struct DelegateEntry {
        QPointer<QObject> view;
        handlers::QuickDelegateRow row;
    };
    std::unordered_map<quint64, DelegateEntry> delegateEntries_;
    std::unordered_map<const QObject *, std::vector<quint64>> delegateKeysByView_;
    quint64 nextDelegateKey_ = 1;

    // Outstanding requests being polled. Keyed by requestId.
    QHash<QString, PendingRequest> pendingRequests_;

    std::optional<PendingRequest> parseRequest(const QJsonObject &msg,
                                               QJsonObject *immediateResult) noexcept;

    /// The tracked object `path` leads to right now, or nullptr.
    /// GUI thread only!
    QObject *resolveTarget(const QString &path) const noexcept;
    /// GUI thread only!
    QJsonArray delegateKeysFor(QObject *view,
                               const std::vector<handlers::QuickDelegateRow> &rows) noexcept;
    /// GUI thread only!
    void eraseDelegateEntry(quint64 key) noexcept;
    /// GUI thread only!
    QObject *delegateByKey(quint64 key, ActionOutcome &outcome) noexcept;
    /// GUI thread only. The changes of `view` its delegates are checked against.
    handlers::ViewGenerationsGetter generationsOf(QObject *view) noexcept;

    /// Time left until the request's deadline, negative once it has passed.
    static qint64 remainingMs(const PendingRequest &request) noexcept;

    AttemptKind tryProcess(PendingRequest &request, QJsonObject *result) noexcept;
    void adjustPollTimer() noexcept;

    QJsonObject buildResult(const PendingRequest &request,
                            const ActionOutcome &outcome) const noexcept;
    QJsonObject buildTimeoutResult(const PendingRequest &request) const noexcept;
    QJsonObject buildEarlyErrorResult(const QString &requestId,
                                      qtiva::ipc::playback::Command command,
                                      qtiva::ipc::playback::Error error,
                                      const QString &diagnostic) const noexcept;
};
} // namespace qtiva::agent::playback
