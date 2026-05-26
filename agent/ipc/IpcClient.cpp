#include "IpcClient.hpp"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QLocalSocket>

#include "IpcTransport.hpp"
#include "common/ipc_protocol.hpp"
#include "common/ipc_playback_protocol.hpp"

#if defined(Q_OS_ANDROID)
#include "AbstractSocketListener.hpp"
#endif

Q_LOGGING_CATEGORY(lcAgentIpcClient, "qtiva.agent.ipc.client")

namespace qtiva::agent::ipc {
using namespace qtiva::ipc;

IpcClient::IpcClient(QObject *parent) noexcept
    : QObject(parent)
{
    transport_ = new IpcTransport(this);

    connect(transport_, &IpcTransport::connected, this, &IpcClient::sendHello);
    connect(transport_, &IpcTransport::disconnected, this, &IpcClient::handleDisconnection);
    connect(transport_, &IpcTransport::messageReceived, this, &IpcClient::handleMessage);
    connect(transport_, &IpcTransport::errorOccurred, this, [this](const QString &err) {
        if (state_ != State::ClosedGracefully) {
            qCDebug(lcAgentIpcClient) << "Transport error:" << err;
            emit errorOccured();
        }
    });

#if defined(Q_OS_ANDROID)
    androidListener_ = new AbstractSocketListener(this);
    connect(androidListener_, &AbstractSocketListener::connectionAccepted, transport_,
            &IpcTransport::adoptConnectedSocket);
    connect(androidListener_, &AbstractSocketListener::errorOccurred, this,
            [this](const QString &err) {
                if (state_ != State::ClosedGracefully) {
                    qCDebug(lcAgentIpcClient) << "Android listener error:" << err;
                    emit errorOccured();
                }
            });
#endif
}

void IpcClient::start(const QString &serverName) noexcept
{
#if defined(Q_OS_ANDROID)
    androidListener_->listen(serverName);
#else
    transport_->connectToServer(serverName);
#endif
}

void IpcClient::flushOutgoing(int msecs) noexcept
{
    if (!transport_) {
        return;
    }
    auto *socket = transport_->socket();
    if (!socket) {
        return;
    }
    socket->flush();
    socket->waitForBytesWritten(msecs);
}

void IpcClient::sendHello() noexcept
{
    qCDebug(lcAgentIpcClient) << "Transport connected, sending agent_hello";
    state_ = State::WaitingForHello;

    QJsonObject hello;
    hello.insert(QLatin1String(key::kType), QLatin1String(msg::kAgentHello));
    hello.insert(QLatin1String(key::kPid), static_cast<qint64>(QCoreApplication::applicationPid()));

    if (!transport_->sendMessage(hello)) {
        qCDebug(lcAgentIpcClient) << "Failed to send agent_hello";
        emit errorOccured();
    }
}

void IpcClient::handleDisconnection() noexcept
{
    if (state_ != State::ClosedGracefully) {
        qCDebug(lcAgentIpcClient) << "Transport disconnected";
        state_ = State::Disconnected;
        // TODO: do we need to handle *bad* disconnection on AUT side?
        emit disconnected();
    }
}

void IpcClient::handleMessage(const QJsonObject &msg) noexcept
{
    const auto type = msg.value(QLatin1String(key::kType)).toString();

    if (state_ == State::WaitingForHello) {
        if (type != QLatin1String(msg::kDaemonHello)) {
            qCDebug(lcAgentIpcClient) << "Expected daemon_hello, got:" << type;
            return;
        }
        qCDebug(lcAgentIpcClient) << "Received daemon_hello, handshake complete";
        state_ = State::Ready;
        emit connected();
        return;
    }

    if (state_ != State::Ready) {
        qCDebug(lcAgentIpcClient) << "Message before handshake complete:" << type;
        return;
    }

    if (type == QLatin1String(msg::kSetMode)) {
        const auto mode = msg.value(QLatin1String(key::kMode)).toString();
        if (mode == mode::kRecord) {
            emit modeUpdated(false);
        }
        else if (mode == mode::kVerification) {
            emit modeUpdated(true);
        }
        else {
            Q_UNREACHABLE();
        }
    }
    else if (type == QLatin1String(msg::kPauseRecording)) {
        emit pauseOrResumeRecording(false);
    }
    else if (type == QLatin1String(msg::kResumeRecording)) {
        emit pauseOrResumeRecording(true);
    }
    else if (type == QLatin1String(msg::kClearVerification)) {
        emit clearVerification();
    }
    else if (type == QLatin1String(msg::kSelectElement)) {
        emit selectElement(msg);
    }
    else if (type == QLatin1String(msg::kCloseApp)) {
        qCDebug(lcAgentIpcClient) << "Closing required";
        Q_ASSERT(state_ == State::Ready);
        state_ = State::ClosedGracefully;
        emit closingRequired();
    }
    else if (type == QLatin1String(playback::msg::kPlaybackRequest)) {
        emit playbackRequestReceived(msg);
    }
    else if (type == QLatin1String(msg::kDaemonHello)) {
        qCDebug(lcAgentIpcClient) << "Ignoring late daemon_hello";
    }
    else {
        qCDebug(lcAgentIpcClient) << "Unknown message type:" << type;
    }
}

bool IpcClient::sendTyped(const char *type, QJsonObject payload) noexcept
{
    if (state_ != State::Ready) {
        qCDebug(lcAgentIpcClient) << "Send before Ready, dropping" << type;
        return false;
    }
    payload.insert(QLatin1String(key::kType), QLatin1String(type));
    return transport_->sendMessage(payload);
}

bool IpcClient::sendActionRecorded(const QJsonObject &payload) noexcept
{
    return sendTyped(msg::kActionRecorded, payload);
}

bool IpcClient::sendCommentRecorded(const QString &text) noexcept
{
    QJsonObject payload;
    payload.insert(QLatin1String(key::kComment), text);
    return sendTyped(msg::kCommentRecorded, payload);
}

bool IpcClient::sendVerificationData(const QJsonObject &payload) noexcept
{
    return sendTyped(msg::kVerificationData, payload);
}

bool IpcClient::sendVerificationProperties(const QJsonObject &payload) noexcept
{
    return sendTyped(msg::kVerificationProperties, payload);
}

bool IpcClient::sendAgentClosing() noexcept
{
    if (state_ != State::Ready) {
        return false;
    }
    QJsonObject payload;
    payload.insert(QLatin1String(key::kType), QLatin1String(msg::kAgentClosing));
    return transport_->sendMessage(payload);
}

bool IpcClient::sendPlaybackResult(const QJsonObject &payload) noexcept
{
    const bool ok = sendTyped(playback::msg::kPlaybackResult, payload);
    if (ok) {
        flushOutgoing();
    }
    return ok;
}
} // namespace qtiva::agent::ipc
