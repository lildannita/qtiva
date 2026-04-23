#include "IpcTransport.hpp"

#include <QLoggingCategory>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalSocket>
#include <QTimer>

#include "common/ipc_protocol.hpp"

Q_LOGGING_CATEGORY(lcAgentIpcTransport, "qtiva.agent.ipc.transport")

namespace qtiva::agent::ipc {
using namespace qtiva::ipc;

IpcTransport::IpcTransport(QObject *parent) noexcept
    : QObject(parent)
{
    socket_ = new QLocalSocket(this);
    connect(socket_, &QLocalSocket::readyRead, this, &IpcTransport::readMsg);
    connect(socket_, &QLocalSocket::connected, this, &IpcTransport::connected);
    connect(socket_, &QLocalSocket::disconnected, this, &IpcTransport::disconnected);
    connect(socket_, &QLocalSocket::errorOccurred, this, [this] {
        if (socket_) {
            emit errorOccurred(socket_->errorString());
        }
    });
}

void IpcTransport::connectToServer(const QString &serverName) noexcept
{
    if (serverName.isEmpty()) {
        emit errorOccurred(QStringLiteral("empty server name"));
        return;
    }

    qCDebug(lcAgentIpcTransport) << "Connecting to" << serverName;
    socket_->connectToServer(serverName);
}

void IpcTransport::adoptConnectedSocket(qintptr socketDescriptor) noexcept
{
    if (!socket_->setSocketDescriptor(socketDescriptor, QLocalSocket::ConnectedState,
                                      QIODevice::ReadWrite)) {
        emit errorOccurred(
            QStringLiteral("setSocketDescriptor failed: %1").arg(socket_->errorString()));
        return;
    }
    qCDebug(lcAgentIpcTransport) << "Adopted connected socket descriptor" << socketDescriptor;

    // QLocalSocket::connected() does not fire for a descriptor that is already
    // in ConnectedState. Deferring the emission ensures that callers who wire
    // up their slots after calling adoptConnectedSocket() still receive it.
    QTimer::singleShot(0, this, [this] {
        if (socket_ && socket_->state() == QLocalSocket::ConnectedState) {
            emit connected();
        }
    });
}

bool IpcTransport::sendMessage(const QJsonObject &msg) noexcept
{
    if (!socket_ || socket_->state() != QLocalSocket::ConnectedState) {
        qCDebug(lcAgentIpcTransport) << "sendMessage: not connected";
        return false;
    }

    const QByteArray frame = protocol::encode(msg);
    const qint64 written = socket_->write(frame);
    if (written != frame.size()) {
        qCDebug(lcAgentIpcTransport)
            << "sendMessage: short write" << written << "of" << frame.size();
        return false;
    }
    return true;
}

bool IpcTransport::isConnected() const noexcept
{
    return socket_ && socket_->state() == QLocalSocket::ConnectedState;
}

void IpcTransport::readMsg() noexcept
{
    buffer_.append(socket_->readAll());

    // Advance readOffset_ instead of chopping the buffer every iteration
    // to stay O(N) in total bytes rather than O(N²).
    while (true) {
        const auto available = buffer_.size() - readOffset_;
        if (available < protocol::kHeaderSize) {
            break;
        }

        const auto payloadSize = protocol::readPayloadLength(buffer_.constData() + readOffset_);
        if (payloadSize > protocol::kMaxPayloadSize) {
            qCDebug(lcAgentIpcTransport) << "Payload exceeds max size:" << payloadSize;
            socket_->abort();
            emit errorOccurred(QStringLiteral("payload too large"));
            return;
        }

        const auto frameSize = protocol::kHeaderSize + static_cast<int>(payloadSize);
        if (available < frameSize) {
            break;
        }

        const QByteArray payload(buffer_.constData() + readOffset_ + protocol::kHeaderSize,
                                 static_cast<int>(payloadSize));
        readOffset_ += frameSize;

        QJsonParseError parseError{};
        const auto doc = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            qCDebug(lcAgentIpcTransport) << "Malformed JSON frame:" << parseError.errorString();
            continue;
        }
        emit messageReceived(doc.object());
    }

    // Compact only when more than half the buffer has been consumed,
    // amortizing the memmove cost over multiple reads
    if (readOffset_ > 0 && readOffset_ * 2 > buffer_.size()) {
        buffer_.remove(0, readOffset_);
        readOffset_ = 0;
    }
}
} // namespace qtiva::agent::ipc
