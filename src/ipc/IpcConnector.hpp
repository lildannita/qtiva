#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include "cpp/Platform.hpp"
#include "cpp/LaunchInfo.hpp"

QT_BEGIN_NAMESPACE
class QAbstractSocket;
class QTcpSocket;
class QLocalServer;
QT_END_NAMESPACE

namespace qtiva::ipc {
class IpcConnection;
class IpcConnector : public QObject {
    Q_OBJECT
public:
    explicit IpcConnector(core::LaunchInfo launchInfo, QObject *parent = nullptr) noexcept;
    ~IpcConnector() noexcept override
    {
        stop();
    }

    /// Begin listening (desktop) or connecting (Android).
    /// @return false if the underlying server/socket could not be started.
    bool start() noexcept;
    /// Re-arm the connector for another connection attempt (Android only).
    /// Recreates the QTcpSocket and re-issues connectToHost. Intended to be
    /// called from AppInstance during the launch phase when the previous
    /// attempt was dropped before the agent finished its handshake (typical
    /// race during cold-start of the AUT process).
    /// @return false if called on a desktop connector or socket setup failed.
    bool restart() noexcept;

    /// Graceful shutdown: close the IPC connection, wait for peer ack.
    void stop() noexcept
    {
        doStop(false);
    }

    /// Immediate shutdown: abort the connection without waiting.
    void forceStop() noexcept
    {
        doStop(true);
    }

    /// Send a JSON message to the connected agent.
    /// @return true if the message was written, false if not connected.
    bool sendMessage(const QJsonObject &message) noexcept;

signals:
    /// Agent successfully connected via IPC.
    void agentConnected();
    /// Fatal connection error (timeout, disconnect, protocol error).
    void agentConnectionError(const QString &error);
    /// IPC connection has been fully closed (after stop/forceStop).
    void agentConnectionClosed();
    /// JSON message received from the agent.
    void agentMessageReceived(const QJsonObject &message);

private slots:
    void handleError(const QString &error) noexcept;

private:
    bool isStarted_ = false;
    core::Platform platform_;
    std::optional<QString> ipcServerName_ = std::nullopt;
    std::optional<uint16_t> ipcServerPort_ = std::nullopt;

    QLocalServer *desktopIpcServer_ = nullptr;
    QTcpSocket *androidIpcSocket_ = nullptr;
    IpcConnection *connection_ = nullptr;

    QTimer closeTimeoutTimer_;
    IpcConnection *closingConnection_ = nullptr;

    void configureConnection(IpcConnection *connection) noexcept;
    void unconfigureConnection() noexcept;

    void stopDesktopLocalServer() noexcept;
    void abortAndroidTcpSocket() noexcept;
    void initAndroidTcpSocket() noexcept;
    void doStop(bool force) noexcept;
};
} // namespace qtiva::ipc
