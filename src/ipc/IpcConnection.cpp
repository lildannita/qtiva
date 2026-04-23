#include "IpcConnection.hpp"

#include <QIODevice>
#include <QLocalSocket>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLoggingCategory>

#include "common/ipc_protocol.hpp"

Q_LOGGING_CATEGORY(lcIpc, "qtiva.ipc.connection")

namespace qtiva::ipc {
IpcConnection::IpcConnection(QLocalSocket *socket, QObject *parent) noexcept
    : QObject(parent)
{
    initDevice(socket);
    bindLocalSocketSignals(socket);
}

IpcConnection::IpcConnection(QTcpSocket *socket, QObject *parent) noexcept
    : QObject(parent)
{
    initDevice(socket);
    bindTcpSocketSignals(socket);
}

void IpcConnection::initDevice(QIODevice *device) noexcept
{
    assert(device != nullptr);
    device_ = device;
    device_->setParent(this);
    connect(device_, &QIODevice::readyRead, this, [this] {
        if (state_ != State::Open) {
            return;
        }
        buffer_.append(device_->readAll());
        tryExtractMessages();
    });
}

void IpcConnection::bindLocalSocketSignals(QLocalSocket *socket) noexcept
{
    connect(socket, &QLocalSocket::errorOccurred, this,
            [this] { emit errorOccurred(device_->errorString()); });
    connect(socket, &QLocalSocket::disconnected, this, &IpcConnection::onDisconnected);
}

void IpcConnection::bindTcpSocketSignals(QTcpSocket *socket) noexcept
{
    connect(socket, &QTcpSocket::errorOccurred, this,
            [this] { emit errorOccurred(device_->errorString()); });
    connect(socket, &QTcpSocket::disconnected, this, &IpcConnection::onDisconnected);
}

bool IpcConnection::sendMessage(const QJsonObject &message) noexcept
{
    if (state_ != State::Open) {
        qCWarning(lcIpc) << "Cannot send message: connection is not open";
        return false;
    }
    if (!device_->isOpen()) {
        emit errorOccurred(tr("Cannot send message: device is not open"));
        return false;
    }
    const auto msg = protocol::encode(message);
    const auto msgLength = msg.length();
    const auto result = device_->write(msg);
    if (msgLength != result) {
        emit errorOccurred(
            tr("Failed to send message to agent correctly (message length = %1 | bytes sent = %2)")
                .arg(msgLength)
                .arg(result));
        return false;
    }
    return true;
}

void IpcConnection::tryExtractMessages() noexcept
{
    while (buffer_.size() >= protocol::kHeaderSize) {
        const uint32_t payloadLen = protocol::readPayloadLength(buffer_.constData());

        if (payloadLen > protocol::kMaxPayloadSize) {
            const auto message = tr("Payload too large: %1 bytes").arg(payloadLen);
            emit errorOccurred(message);
            return;
        }

        const int frameSize = protocol::kHeaderSize + static_cast<int>(payloadLen);
        if (buffer_.size() < frameSize) {
            // Wait for more data
            break;
        }

        const QByteArray payload = buffer_.mid(protocol::kHeaderSize, static_cast<int>(payloadLen));
        buffer_.remove(0, frameSize);

        QJsonParseError parseError;
        const auto doc = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            const auto message = tr("Invalid JSON message: %1").arg(parseError.errorString());
            emit errorOccurred(message);
            return;
        }

        emit messageReceived(doc.object());
    }
}

void IpcConnection::closeGracefully() noexcept
{
    if (state_ != State::Open) {
        return;
    }
    state_ = State::Closing;

    if (auto *socket = qobject_cast<QLocalSocket *>(device_)) {
        socket->disconnectFromServer();
        return;
    }

    if (auto *socket = qobject_cast<QTcpSocket *>(device_)) {
        socket->disconnectFromHost();
        return;
    }
}

void IpcConnection::abortImmediately() noexcept
{
    if (state_ == State::Closed) {
        return;
    }
    state_ = State::Closed;

    if (auto *socket = qobject_cast<QLocalSocket *>(device_)) {
        socket->abort();
        return;
    }

    if (auto *socket = qobject_cast<QTcpSocket *>(device_)) {
        socket->abort();
        return;
    }
}

void IpcConnection::onDisconnected() noexcept
{
    // Avoid double-emit: abortImmediately() already sets Closed
    // and may still trigger the disconnected signal from the socket.
    if (state_ == State::Closed) {
        return;
    }
    state_ = State::Closed;
    emit connectionLost();
}
} // namespace qtiva::ipc
