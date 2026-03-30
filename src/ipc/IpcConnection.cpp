#include "IpcConnection.hpp"

#include <QIODevice>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalSocket>
#include <QLoggingCategory>

#include "ipc_protocol.hpp"

Q_LOGGING_CATEGORY(lcIpc, "qtiva.ipc")

namespace qtiva::ipc {
IpcConnection::IpcConnection(QIODevice *device, QObject *parent) noexcept
    : QObject(parent)
    , device_(device)
{
    assert(device_ != nullptr);
    device_->setParent(this);
    connect(device_, &QIODevice::readyRead, this, &IpcConnection::onReadyRead);
    if (auto *localSocket = qobject_cast<QLocalSocket *>(device_)) {
        connect(localSocket, &QLocalSocket::disconnected, this, &IpcConnection::connectionLost);
    }
}

void IpcConnection::sendMessage(const QJsonObject &msg) noexcept
{
    if (!device_ || !device_->isOpen()) {
        qCWarning(lcIpc) << "Cannot send message: device is not open";
        return;
    }
    device_->write(protocol::encode(msg));
}

void IpcConnection::onReadyRead() noexcept
{
    buffer_.append(device_->readAll());
    tryExtractMessages();
}

void IpcConnection::tryExtractMessages() noexcept
{
    while (buffer_.size() >= protocol::kHeaderSize) {
        const uint32_t payloadLen = protocol::readPayloadLength(buffer_.constData());

        if (payloadLen > protocol::kMaxPayloadSize) {
            qCCritical(lcIpc) << "Payload too large:" << payloadLen << "bytes, dropping connection";
            buffer_.clear();
            emit connectionLost();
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
            qCWarning(lcIpc) << "Invalid JSON message:" << parseError.errorString();
            continue;
        }

        emit messageReceived(doc.object());
    }
}
} // namespace qtiva::ipc
