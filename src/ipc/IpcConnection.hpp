#pragma once

#include <QObject>
#include <QByteArray>
#include <QJsonObject>

QT_BEGIN_NAMESPACE
class QIODevice;
class QLocalSocket;
class QTcpSocket;
QT_END_NAMESPACE

namespace qtiva::ipc {
class IpcConnection : public QObject {
    Q_OBJECT
public:
    enum class State { Open, Closing, Closed };
    Q_ENUM(State)

    explicit IpcConnection(QLocalSocket *socket, QObject *parent = nullptr) noexcept;
    explicit IpcConnection(QTcpSocket *socket, QObject *parent = nullptr) noexcept;

    /// Encode and send a JSON message.
    /// @return true if the message was fully written to the device.
    bool sendMessage(const QJsonObject &message) noexcept;

    /// Initiate a graceful disconnect. Signal connectionLost will be emitted
    /// when the peer acknowledges the shutdown.
    void closeGracefully() noexcept;

    /// Immediately abort the connection. No connectionLost is emitted.
    void abortImmediately() noexcept;

signals:
    void messageReceived(const QJsonObject &message);
    void errorOccurred(const QString &message);

    /// Emitted when the connection is lost (graceful disconnect or peer drop).
    void connectionLost();

private:
    QIODevice *device_ = nullptr;
    QByteArray buffer_;
    State state_ = State::Open;

    void initDevice(QIODevice *device) noexcept;
    void bindLocalSocketSignals(QLocalSocket *socket) noexcept;
    void bindTcpSocketSignals(QTcpSocket *socket) noexcept;
    void tryExtractMessages() noexcept;
    void onDisconnected() noexcept;
};
} // namespace qtiva::ipc
