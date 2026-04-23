#pragma once

#include <QObject>
#include <QJsonObject>

namespace qtiva::agent::ipc {
class IpcTransport;
#if defined(Q_OS_ANDROID)
class AbstractSocketListener;
#endif

class IpcClient : public QObject {
    Q_OBJECT
public:
    explicit IpcClient(QObject *parent = nullptr) noexcept;

    void start(const QString &serverName) noexcept;
    void flushOutgoing(int msecs = 200) noexcept;
    bool isReady() const noexcept
    {
        return state_ == State::Ready;
    }

    bool sendActionRecorded(const QJsonObject &payload) noexcept;
    bool sendCommentRecorded(const QString &text) noexcept;
    bool sendVerificationData(const QJsonObject &payload) noexcept;
    bool sendVerificationProperties(const QJsonObject &payload) noexcept;
    bool sendAgentClosing() noexcept;
    bool sendPlaybackResult(const QJsonObject &payload) noexcept;

signals:
    void connected();
    void disconnected();
    void modeUpdated(bool isVerificationMode);
    void pauseOrResumeRecording(bool isResume);
    void clearVerification();
    void selectElement(const QJsonObject &msg);
    void closingRequired();
    void playbackRequestReceived(const QJsonObject &msg);
    void errorOccured();

private slots:
    void sendHello() noexcept;
    void handleDisconnection() noexcept;
    void handleMessage(const QJsonObject &msg) noexcept;

private:
    enum class State { Disconnected, WaitingForHello, Ready, ClosedGracefully };
    State state_ = State::Disconnected;

    IpcTransport *transport_ = nullptr;
#if defined(Q_OS_ANDROID)
    AbstractSocketListener *androidListener_ = nullptr;
#endif

    bool sendTyped(const char *type, QJsonObject payload) noexcept;
};
} // namespace qtiva::agent::ipc
