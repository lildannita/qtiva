#pragma once

#include <QObject>
#include <QByteArray>
#include <QJsonObject>

QT_BEGIN_NAMESPACE
class QIODevice;
QT_END_NAMESPACE

namespace qtiva::ipc {
class IpcConnection : public QObject {
    Q_OBJECT
public:
    explicit IpcConnection(QIODevice *device, QObject *parent = nullptr) noexcept;

    void sendMessage(const QJsonObject &msg) noexcept;
    QIODevice *device() const noexcept
    {
        return device_;
    }

signals:
    void messageReceived(const QJsonObject &msg);
    void connectionLost();

private slots:
    void onReadyRead() noexcept;

private:
    QIODevice *device_ = nullptr;
    QByteArray buffer_;

    void tryExtractMessages() noexcept;
};
} // namespace qtiva::ipc
