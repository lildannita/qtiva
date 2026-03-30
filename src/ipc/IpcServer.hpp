#pragma once

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE
class QLocalServer;
QT_END_NAMESPACE

namespace qtiva::ipc {
class IpcConnection;
class IpcServer : public QObject {
    Q_OBJECT
public:
    explicit IpcServer(const QString &serverName, QObject *parent = nullptr) noexcept;
    ~IpcServer() noexcept override
    {
        stop();
    }

    bool start() noexcept;
    void stop() noexcept;

    QString serverName() const noexcept
    {
        return serverName_;
    }

signals:
    void agentConnected(qtiva::ipc::IpcConnection *connection);
    void listenError(const QString &errorString);

private slots:
    void onNewConnection() noexcept;

private:
    QString serverName_;
    QLocalServer *server_ = nullptr;
};
} // namespace qtiva::ipc
