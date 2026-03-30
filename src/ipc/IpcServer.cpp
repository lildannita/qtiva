#include "IpcServer.hpp"

#include <QLocalServer>
#include <QLocalSocket>
#include <QLoggingCategory>

#include "ipc/IpcConnection.hpp"

Q_LOGGING_CATEGORY(lcIpcServer, "qtiva.ipc.server")

namespace qtiva::ipc {
IpcServer::IpcServer(const QString &serverName, QObject *parent) noexcept
    : QObject(parent)
    , serverName_(serverName)
    , server_(new QLocalServer(this))
{
    connect(server_, &QLocalServer::newConnection, this, &IpcServer::onNewConnection);
}

bool IpcServer::start() noexcept
{
    // Remove stale socket file if exists
    QLocalServer::removeServer(serverName_);

    if (!server_->listen(serverName_)) {
        const auto err = server_->errorString();
        qCCritical(lcIpcServer) << "Failed to listen on" << serverName_ << ":" << err;
        emit listenError(err);
        return false;
    }

    qCInfo(lcIpcServer) << "Listening on" << serverName_;
    return true;
}

void IpcServer::stop() noexcept
{
    if (server_->isListening()) {
        server_->close();
        qCDebug(lcIpcServer) << "Stopped listening on" << serverName_;
    }
}

void IpcServer::onNewConnection() noexcept
{
    while (server_->hasPendingConnections()) {
        auto *socket = server_->nextPendingConnection();
        if (!socket) {
            continue;
        }

        qCInfo(lcIpcServer) << "Agent connected on" << serverName_;

        auto *connection = new IpcConnection(socket, this);
        emit agentConnected(connection);
    }
}
} // namespace qtiva::ipc
