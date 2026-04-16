#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>

QT_BEGIN_NAMESPACE
class QLocalSocket;
QT_END_NAMESPACE

namespace qtiva::agent::ipc {
class IpcTransport : public QObject {
    Q_OBJECT
public:
    explicit IpcTransport(QObject *parent = nullptr) noexcept;

    /// Desktop path: create a QLocalSocket and connect to the named server.
    void connectToServer(const QString &serverName) noexcept;
    /// Android path: wrap an already-connected file descriptor into a QLocalSocket.
    void adoptConnectedSocket(qintptr socketDescriptor) noexcept;
    QLocalSocket *socket() const noexcept
    {
        return socket_;
    }

    bool sendMessage(const QJsonObject &msg) noexcept;
    bool isConnected() const noexcept;

signals:
    void connected();
    void disconnected();
    void messageReceived(const QJsonObject &msg);
    void errorOccurred(const QString &what);

private slots:
    void readMsg() noexcept;

private:
    QLocalSocket *socket_ = nullptr;
    QByteArray buffer_;
    int readOffset_ = 0;
};

} // namespace qtiva::agent::ipc
