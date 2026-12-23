#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QProcess>
#include <optional>

#include "cpp/AndroidLaunch.hpp"
#include "cpp/LaunchCommand.hpp"
#include "cpp/LaunchInfo.hpp"
#include "cpp/Platform.hpp"

namespace qtiva::ipc {
class IpcConnector;
} // namespace qtiva::ipc

namespace qtiva::app {
#ifdef _WIN32
class WindowsInjector;
#endif
class AppInstance : public QObject {
    Q_OBJECT
public:
    explicit AppInstance(const QString &instanceId, core::LaunchInfo launchInfo,
                         QObject *parent = nullptr) noexcept;
    ~AppInstance() noexcept override;

    /// Start the application process (desktop) or begin IPC connection (Android).
    /// The launch fails when the agent does not connect in `timeoutMs`.
    void run(std::optional<int> timeoutMs = std::nullopt) noexcept;
    /// Initiate graceful shutdown: notify agent, close IPC, terminate process.
    /// The process is killed when `timeoutMs` is over.
    void close(std::optional<int> timeoutMs = std::nullopt) noexcept;
    /// Immediately kill everything without waiting.
    void forceClose() noexcept;
    /// Send a JSON message to the connected agent.
    bool sendMessage(const QJsonObject &message) noexcept;

    const QString &instanceId() const noexcept
    {
        return instanceId_;
    }
    const QString &appId() const noexcept
    {
        return appId_;
    }
    const QString &profileKey() const noexcept
    {
        return profileKey_;
    }
    core::Platform platform() const noexcept
    {
        return platform_;
    }

    bool isPaused() const noexcept
    {
        return paused_;
    }
    void setPaused(bool paused) noexcept
    {
        paused_ = paused;
    }

    bool isLaunching() const noexcept
    {
        return state_ == State::Starting || state_ == State::WaitingForAgent
               || state_ == State::WaitingForHandshake;
    }
    bool isRunning() const noexcept
    {
        return state_ == State::Running;
    }
    bool isClosing() const noexcept
    {
        return state_ == State::Closing;
    }
    bool isFailed() const noexcept
    {
        return state_ == State::Failed;
    }
    const QString &closeError() const noexcept
    {
        return closeError_;
    }

    QString platformIconPath() const noexcept;
    QString platformDisplayName() const noexcept;

signals:
    /// Agent successfully connected via IPC.
    void agentConnected();
    /// Instance shut down (gracefully or after forceClose).
    void closed();
    /// Failed to launch: process did not start or agent did not connect.
    void launchFailed(const QString &error);
    /// Error after successful launch: connection lost or process crashed.
    void criticalError(const QString &error);
    /// JSON message received from the agent.
    void agentMessage(const QJsonObject &message);
    /// stdout/stderr output from the application process (desktop only).
    void processOutput(const QString &output);

private slots:
    void onAgentConnected() noexcept;
    void onAgentConnectionError(const QString &error) noexcept;
    void onAgentConnectionClosed() noexcept;
    void onAgentMessageReceived(const QJsonObject &message) noexcept;
    void onProcessStarted() noexcept;
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) noexcept;
    void onProcessError() noexcept;
    void onLaunchTimeout() noexcept;
    void onCloseTimeout() noexcept;

private:
    /// Lifecycle states of an application instance.
    enum class State {
        Starting, ///< Process is being launched (desktop only).
        WaitingForAgent, ///< Process started, awaiting agent IPC.
        WaitingForHandshake, ///< Agent IPC connected, awaiting hello from agent.
        Running, ///< Handshake complete, fully operational.
        Closing, ///< Graceful shutdown in progress.
        Closed, ///< Successfully shut down.
        Failed, ///< Terminal error state.
    };
    State state_ = State::Starting;

    QString instanceId_;
    QString appId_;
    QString profileKey_;
    core::Platform platform_;

    ipc::IpcConnector *ipcConnector_ = nullptr;
    bool ipcStarted_ = false;
    bool ipcClosed_ = false;
    bool processClosed_ = false;
    QString pendingIpcError_;
    QString closeError_;
    bool agentClosingReceived_ = false;
    bool paused_ = false;

    QProcess *process_ = nullptr;
#ifdef _WIN32
    WindowsInjector *winInjector_ = nullptr;
#endif
    std::optional<core::LaunchCommand> desktopLaunchCommand_ = std::nullopt;
    std::optional<core::AndroidLaunch> androidLaunchInfo_ = std::nullopt;

    QTimer launchTimer_;
    QTimer closeTimer_;

    void startIpcConnector() noexcept;
    void checkCloseComplete() noexcept;
    void cleanupAndroid() noexcept;

    bool isProcessRunning() const noexcept;
    void killProcess() noexcept;
};
} // namespace qtiva::app
