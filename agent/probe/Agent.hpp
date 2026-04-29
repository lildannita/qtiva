#pragma once

#include <QObject>

#include <set>
#include <vector>
#include <atomic>

#include "LaunchEnv.hpp"

QT_BEGIN_NAMESPACE
class QTimer;
class QThread;
QT_END_NAMESPACE

namespace qtiva::agent::ipc {
class IpcClient;
} // namespace qtiva::agent::ipc

namespace qtiva::agent::record {
class ActionRecorder;
} // namespace qtiva::agent::record

namespace qtiva::agent::verification {
class VerificationController;
} // namespace qtiva::agent::verification

namespace qtiva::agent::playback {
class PlaybackDispatcher;
class GuiBridge;
} // namespace qtiva::agent::playback

namespace qtiva::agent {
class Agent final : public QObject {
    Q_OBJECT
public:
    static bool initialized() noexcept;
    static void initializeAgent(LaunchEnv launchEnv) noexcept;

    static void startup() noexcept;

    static void addObject(QObject *obj, bool embryo) noexcept;
    static void removeObject(QObject *obj) noexcept;

signals:
    void objectCreated(QObject *obj);
    void objectDestroyed(QObject *obj);
    void objectReparented(QObject *obj);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void finishInitialization() noexcept;
    void handleObjectsQueue() noexcept;
    void handleCloseRequest() noexcept;
    void harakiri() noexcept;

private:
    struct QueuedObject {
        QObject *obj;
        enum Type { Create, Destroy } type;
    };

    static QAtomicPointer<Agent> s_agentInstance_;

    LaunchMode mode_;
    QTimer *queueTimer_ = nullptr;

    ipc::IpcClient *ipcClient_ = nullptr;
    // Record mode only:
    record::ActionRecorder *recorder_ = nullptr;
    verification::VerificationController *verification_ = nullptr;
    // Playback mode only:
    playback::PlaybackDispatcher *playbackDispatcher_ = nullptr;
    QThread *playbackThread_ = nullptr;
    playback::GuiBridge *guiBridge_ = nullptr;

    // Object tracking
    std::set<const QObject *> knownObjects_;
    std::vector<QueuedObject> queuedObjects_;
    std::vector<QObject *> reparentedObjects_;

    // Agent state
    bool verificationMode_ = false;
    bool paused_ = false;
    std::atomic<bool> closeInitiatedOutside_{ false };
    std::atomic<bool> ipcErrorOccured_{ false };

    static Agent *instance() noexcept;

    explicit Agent(LaunchEnv launchEnv) noexcept;
    ~Agent() noexcept override;
    Agent(const Agent &) = delete;
    Agent &operator=(const Agent &) = delete;

    bool isKnownObject(QObject *obj) const noexcept;
    bool isInternalObject(QObject *obj) const noexcept;
    bool isIgnoredObject(QObject *obj) const noexcept;

    void addObjectToQueue(QObject *obj, QueuedObject::Type type) noexcept;
    void removeObjectCreationFromQueue(QObject *obj) noexcept;
    bool isObjectInCreationQueue(QObject *obj) const noexcept;
    void explicitObjectCreation(QObject *obj) noexcept;
    void notifyQueueTimer() noexcept;

    void introduceObjectAndItsChildren(QObject *obj) noexcept;
    void findObjectsFromAUTGui() noexcept;
};
} // namespace qtiva::agent
