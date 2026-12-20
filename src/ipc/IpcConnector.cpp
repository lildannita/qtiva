#include "IpcConnector.hpp"

#include <QHostAddress>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTcpSocket>
#include <QLoggingCategory>

#include "ipc/IpcConnection.hpp"

Q_LOGGING_CATEGORY(lcIpcConnector, "qtiva.ipc.connector")

namespace qtiva::ipc {
static constexpr int kDisconnectTimeoutMs = 5000;
IpcConnector::IpcConnector(core::LaunchInfo launchInfo, QObject *parent) noexcept
    : QObject(parent)
    , platform_(launchInfo.platform())
{
    closeTimeoutTimer_.setSingleShot(true);
    connect(&closeTimeoutTimer_, &QTimer::timeout, this, [this] {
        if (!closingConnection_) {
            return;
        }

        auto *connection = closingConnection_;
        closingConnection_ = nullptr;

        emit agentConnectionError(tr("Timed out while waiting for graceful connection shutdown."));

        disconnect(connection, &IpcConnection::connectionLost, this, nullptr);
        connection->abortImmediately();
        connection->deleteLater();
        emit agentConnectionClosed();
    });

    switch (platform_) {
    case core::Platform::Linux:
    case core::Platform::MacOS:
    case core::Platform::Windows: {
        auto desktopLaunchInfoRaw = launchInfo.desktopLaunchInfo();
        assert(desktopLaunchInfoRaw.has_value());
        const auto desktopLaunchInfo = std::move(desktopLaunchInfoRaw.value());
        ipcServerName_ = desktopLaunchInfo.ipcServerName();

        desktopIpcServer_ = new QLocalServer(this);
        connect(desktopIpcServer_, &QLocalServer::newConnection, this, [this] {
            assert(connection_ == nullptr);
            assert(ipcServerName_.has_value());
            assert(desktopIpcServer_ != nullptr);
            while (desktopIpcServer_->hasPendingConnections()) {
                auto *socket = desktopIpcServer_->nextPendingConnection();
                if (!socket) {
                    continue;
                }
                disconnect(desktopIpcServer_, &QLocalServer::newConnection, this, nullptr);
                stopDesktopLocalServer();

                assert(ipcServerName_.has_value());
                qCDebug(lcIpcConnector) << "Agent (desktop) connected on" << *ipcServerName_;
                configureConnection(new IpcConnection(socket, this));

                break;
            }
        });
        break;
    }
    case core::Platform::Android: {
        auto androidLaunchInfoRaw = launchInfo.androidLaunchInfo();
        assert(androidLaunchInfoRaw.has_value());
        const auto androidLaunchInfo = std::move(androidLaunchInfoRaw.value());
        ipcServerPort_ = androidLaunchInfo.port();

        initAndroidTcpSocket();
        break;
    }
    default:
        Q_UNREACHABLE();
    }
}

void IpcConnector::configureConnection(IpcConnection *connection) noexcept
{
    closeTimeoutTimer_.stop();
    closingConnection_ = nullptr;

    // Android-only: the QTcpSocket has just been adopted by IpcConnection
    // (its parent was reset in IpcConnection::initDevice). Drop our remaining
    // signal handlers on it and clear our pointer so we don't dereference a
    // child that IpcConnection's destructor will free.
    if (platform_ == core::Platform::Android && androidIpcSocket_) {
        disconnect(androidIpcSocket_, nullptr, this, nullptr);
        androidIpcSocket_ = nullptr;
    }

    assert(connection != nullptr);
    connection_ = connection;
    connect(connection_, &IpcConnection::messageReceived, this,
            &IpcConnector::agentMessageReceived);
    connect(connection_, &IpcConnection::errorOccurred, this, &IpcConnector::handleError);
    connect(connection_, &IpcConnection::connectionLost, this,
            [this] { handleError(tr("The connection with the agent was unexpectedly lost.")); });

    emit agentConnected();
}

void IpcConnector::unconfigureConnection() noexcept
{
    if (connection_) {
        disconnect(connection_, &IpcConnection::messageReceived, this, nullptr);
        disconnect(connection_, &IpcConnection::errorOccurred, this, nullptr);
        disconnect(connection_, &IpcConnection::connectionLost, this, nullptr);
    }
}

void IpcConnector::handleError(const QString &error) noexcept
{
    emit agentConnectionError(error);
    forceStop();
}

bool IpcConnector::start() noexcept
{
    assert(!isStarted_);

    switch (platform_) {
    case core::Platform::Linux:
    case core::Platform::MacOS:
    case core::Platform::Windows: {
        assert(ipcServerName_.has_value());
        assert(desktopIpcServer_ != nullptr);
        QLocalServer::removeServer(*ipcServerName_);
        if (!desktopIpcServer_->listen(*ipcServerName_)) {
            const auto message = tr("Failed to listen on %1: %2")
                                     .arg(*ipcServerName_, desktopIpcServer_->errorString());
            emit agentConnectionError(message);
            return false;
        }
        isStarted_ = true;
        qCDebug(lcIpcConnector) << "Listening on" << *ipcServerName_;
        return true;
    }
    case core::Platform::Android: {
        assert(ipcServerPort_.has_value());
        assert(androidIpcSocket_ != nullptr);
        androidIpcSocket_->connectToHost(QHostAddress::LocalHost, *ipcServerPort_);
        isStarted_ = true;
        return true;
    }
    default:
        Q_UNREACHABLE();
    }
}

void IpcConnector::doStop(bool force) noexcept
{
    if (!isStarted_) {
        return;
    }
    isStarted_ = false;
    closeTimeoutTimer_.stop();

    switch (platform_) {
    case core::Platform::Linux:
    case core::Platform::MacOS:
    case core::Platform::Windows: {
        assert(desktopIpcServer_ != nullptr);
        stopDesktopLocalServer();
        break;
    }
    case core::Platform::Android: {
        if (!connection_) {
            abortAndroidTcpSocket();
        }
        break;
    }
    default:
        Q_UNREACHABLE();
    }

    if (connection_) {
        auto *connection = connection_;
        unconfigureConnection();
        connection_ = nullptr;

        if (force) {
            closingConnection_ = nullptr;
            connection->abortImmediately();
            connection->deleteLater();
            emit agentConnectionClosed();
        }
        else {
            closingConnection_ = connection;

            connect(connection, &IpcConnection::connectionLost, this, [this, connection] {
                if (closingConnection_ != connection) {
                    return;
                }

                closeTimeoutTimer_.stop();
                closingConnection_ = nullptr;
                connection->deleteLater();
                emit agentConnectionClosed();
            });

            closeTimeoutTimer_.start(kDisconnectTimeoutMs);
            connection->closeGracefully();
        }
    }
    else {
        emit agentConnectionClosed();
    }
}

void IpcConnector::stopDesktopLocalServer() noexcept
{
    if (desktopIpcServer_ && desktopIpcServer_->isListening()) {
        assert(ipcServerName_.has_value());
        desktopIpcServer_->close();
        qCDebug(lcIpcConnector) << "Stopped listening on" << *ipcServerName_;
    }
}

void IpcConnector::abortAndroidTcpSocket() noexcept
{
    if (androidIpcSocket_) {
        disconnect(androidIpcSocket_, &QTcpSocket::connected, this, nullptr);
        disconnect(androidIpcSocket_, &QTcpSocket::errorOccurred, this, nullptr);

        if (androidIpcSocket_->state() != QAbstractSocket::UnconnectedState) {
            androidIpcSocket_->abort();
        }
    }
}

void IpcConnector::initAndroidTcpSocket() noexcept
{
    assert(platform_ == core::Platform::Android);

    // The previous socket (if any) was adopted by an IpcConnection that has
    // since been deleted; the pointer is stale. Just overwrite it.
    androidIpcSocket_ = new QTcpSocket(this);
    connect(androidIpcSocket_, &QTcpSocket::connected, this, [this]() {
        if (!isStarted_) {
            abortAndroidTcpSocket();
            return;
        }

        assert(connection_ == nullptr);
        disconnect(androidIpcSocket_, &QTcpSocket::connected, this, nullptr);

        assert(ipcServerPort_.has_value());
        qCDebug(lcIpcConnector) << "Connected to Android socket on" << *ipcServerPort_;
        configureConnection(new IpcConnection(androidIpcSocket_, this));
    });

    // If initial connect to Android socket failed
    connect(androidIpcSocket_, &QTcpSocket::errorOccurred, this, [this] {
        disconnect(androidIpcSocket_, &QTcpSocket::errorOccurred, this, nullptr);
        if (connection_ == nullptr) {
            assert(ipcServerPort_.has_value());
            const auto message = tr("Failed to connect to TCP socket on %1: %2")
                                     .arg(*ipcServerPort_)
                                     .arg(androidIpcSocket_->errorString());
            handleError(message);
        }
    });
}

bool IpcConnector::restart() noexcept
{
    // Restart is only valid for Android
    assert(platform_ == core::Platform::Android);
    if (platform_ != core::Platform::Android) {
        return false;
    }

    // Invariant after configureConnection nulls androidIpcSocket_:
    //   non-null  -> previous attempt failed before handoff; socket is ours,
    //                clean it up.
    //   null      -> socket was adopted by an IpcConnection (now deleted by
    //                forceStop), we own nothing; just create a fresh one.
    if (androidIpcSocket_) {
        disconnect(androidIpcSocket_, nullptr, this, nullptr);
        androidIpcSocket_->deleteLater();
        androidIpcSocket_ = nullptr;
    }

    // connection_ was already nulled by doStop(force=true); nothing to do here.
    isStarted_ = false;

    initAndroidTcpSocket();

    assert(ipcServerPort_.has_value());
    androidIpcSocket_->connectToHost(QHostAddress::LocalHost, *ipcServerPort_);
    isStarted_ = true;

    return true;
}

bool IpcConnector::sendMessage(const QJsonObject &message) noexcept
{
    if (!isStarted_ || !connection_) {
        return false;
    }
    return connection_->sendMessage(message);
}
} // namespace qtiva::ipc
