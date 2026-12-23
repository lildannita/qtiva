#pragma once

#include <QMap>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <optional>
#include <unordered_set>

#include "cpp/Session.hpp"

QT_BEGIN_NAMESPACE
class QJsonObject;
QT_END_NAMESPACE

namespace qtiva::app {
class AppInstance;
class AppManager : public QObject {
    Q_OBJECT
public:
    /// Terminal cache info for Playback mode
    struct TerminalState {
        bool closedSuccessfully = false;
        // False when the app ended on its own
        bool closeRequested = false;
        QString error;
    };

    explicit AppManager(core::Session &session, QObject *parent = nullptr) noexcept;
    ~AppManager() override;

    /// Launch an application.
    /// @return true if the launch was initiated (async errors arrive via signals).
    bool launchApp(const QString &appId, const QString &profileKey, const QString &instanceId,
                   std::optional<int> timeoutMs = std::nullopt) noexcept;

    /// Gracefully close a specific instance. It is killed when `timeoutMs` is over.
    void closeApp(const QString &instanceId, std::optional<int> timeoutMs = std::nullopt) noexcept;
    /// Gracefully close all running instances, see closeApp().
    void closeAll(std::optional<int> timeoutMs = std::nullopt) noexcept;
    /// Immediately kill all instances.
    void forceCloseAll() noexcept;

    /// Pause recording for a specific instance.
    void pauseApp(const QString &instanceId) noexcept;
    /// Resume recording for a specific instance.
    void resumeApp(const QString &instanceId) noexcept;
    /// Pause or resume recording for all running applications.
    void pauseOrResumeAll(bool isResume) noexcept;
    /// Whether all apps are paused.
    bool allPaused() const noexcept;
    /// Whether all apps are recording (none paused).
    bool allRecording() const noexcept;

    /// Send a JSON message to a specific instance's agent.
    /// @return true if the message was delivered to the IPC layer,
    ///         false if the instance was not found or not running.
    bool sendMessage(const QString &instanceId, const QJsonObject &message) noexcept;
    /// Broadcast a JSON message to all running instances.
    void broadcastMessage(const QJsonObject &message,
                          std::optional<QString> exceptInstance) noexcept;

    /// Check if an instance ID is already in use.
    bool isInstanceIdUsed(const QString &instanceId) const noexcept;
    /// Number of managed instances.
    int instanceCount() const noexcept;
    /// True if there are any instances being tracked.
    bool hasActiveInstances() const noexcept
    {
        return !instances_.isEmpty();
    }
    /// True if a critical error triggered a shutdown sequence.
    bool isShuttingDown() const noexcept
    {
        return shuttingDown_;
    }

    /// Look up an instance by ID. Returns nullptr if not found.
    AppInstance *instance(const QString &instanceId) const noexcept;
    /// Look up an instance terminal cache info by ID. Returns std::nullopt if not found.
    std::optional<TerminalState> terminalState(const QString &instanceId) const noexcept;

signals:
    /// Emitted when launchApp() has initiated the launch sequence.
    void appLaunchStarted(const QString &instanceId);
    /// Agent IPC connection established for an instance.
    void appAgentConnected(const QString &instanceId);
    /// Instance has been fully shut down and removed.
    void appClosed(const QString &instanceId);
    /// Instance failed to launch (non-critical).
    void appLaunchFailed(const QString &instanceId, const QString &error);
    /// Instance suffered a critical post-launch error.
    void appCriticalError(const QString &instanceId, const QString &error);
    /// JSON message received from an instance's agent.
    void appAgentMessage(const QString &instanceId, const QJsonObject &message);
    /// All instances have been shut down (after closeAll or critical shutdown).
    void allAppsClosed();

private:
    core::Session &session_;
    QMap<QString, AppInstance *> instances_;
    QHash<QString, TerminalState> terminalStates_;
    std::unordered_set<QString> closeRequested_;
    bool logAppOutput_ = false;

    bool shuttingDown_ = false;
    QTimer forceCloseTimer_;

    void onInstanceLaunchFailed(const QString &instanceId, const QString &error) noexcept;
    void onInstanceCriticalError(const QString &instanceId, const QString &error) noexcept;
    void onInstanceClosed(const QString &instanceId) noexcept;
    void onForceCloseTimeout() noexcept;

    void wireInstance(const QString &instanceId, AppInstance *instance) noexcept;
    void removeInstance(const QString &instanceId) noexcept;
    void emitAllClosedIfEmpty() noexcept;

    void updateTerminalState(const QString &instanceId, bool isOk, const QString &error) noexcept;
};
} // namespace qtiva::app
