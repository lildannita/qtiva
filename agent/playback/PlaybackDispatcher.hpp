#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QReadWriteLock>
#include <QString>

#include <optional>

#include "common/ipc_playback_protocol.hpp"
#include "handlers/ActionHandler.hpp"

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace qtiva::agent::playback {
class GuiBridge;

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

    // Invoked on the playback thread when the IPC link is lost
    void cancelAllPending() noexcept;

private slots:
    void pollTick() noexcept;

private:
    struct PendingRequest {
        QString requestId;
        qtiva::ipc::playback::Command command = qtiva::ipc::playback::Command::Unknown;
        QString targetPath;
        QJsonObject params;
        int timeoutMs = 0;
        qint64 startedMs = 0;
        // Weak observer of the registered handler. Handlers are owned
        // by the dispatcher's handlers map for the dispatcher's entire
        // lifetime, so a raw pointer is safe here.
        handlers::ActionHandler *handler = nullptr;
        // Most recent "not ready, here's why" outcome from the handler's isReady
        handlers::ActionOutcome lastSoftOutcome;
    };

    enum class AttemptKind {
        /// Couldn't even start - no object in cache, or condition not met.
        /// Keep waiting until timeout.
        KeepWaiting,
        /// Request finished (successfully or with an error) - emit the
        /// result, drop the pending.
        Finalized,
    };

    enum class Readiness { Ready, NotReady, HardError };

    GuiBridge *guiBridge_ = nullptr;
    QTimer *pollTimer_ = nullptr;

    // Raw pointers (not unique_ptr) because Qt 5's QHash::insert takes
    // its value by const-reference and copies it, which is incompatible
    // with move-only types. The dispatcher owns these - qDeleteAll is
    // run in the destructor.
    QHash<qtiva::ipc::playback::Command, handlers::ActionHandler *> handlers_;

    // Path -> live QObject cache, and the reverse. Protected by
    // cacheLock_. QPointer tracks destruction; entries are also
    // cleaned up explicitly via removeObject for deterministic ordering.
    mutable QReadWriteLock cacheLock_;
    QHash<QString, QPointer<QObject>> pathToObject_;
    QHash<QObject *, QString> objectToPath_;

    // Outstanding requests being polled. Keyed by requestId.
    QHash<QString, PendingRequest> pendingRequests_;

    std::optional<PendingRequest> parseRequest(const QJsonObject &msg,
                                               QJsonObject *immediateResult) noexcept;
    QObject *lookupObject(const QString &path) const noexcept;

    AttemptKind tryProcess(PendingRequest &request, QJsonObject *result) noexcept;
    void adjustPollTimer() noexcept;

    QJsonObject buildResult(const PendingRequest &request,
                            const handlers::ActionOutcome &outcome) const noexcept;
    QJsonObject buildTimeoutResult(const PendingRequest &request) const noexcept;
    QJsonObject buildEarlyErrorResult(const QString &requestId,
                                      qtiva::ipc::playback::Command command,
                                      qtiva::ipc::playback::Error error,
                                      const QString &diagnostic) const noexcept;
};
} // namespace qtiva::agent::playback
