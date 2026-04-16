#include "AbstractSocketListener.hpp"

#include <QLoggingCategory>
#include <QSocketNotifier>

#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcAgentIpcListener, "qtiva.agent.ipc.listener")

namespace qtiva::agent::ipc {
bool AbstractSocketListener::listen(const QString &name) noexcept
{
    Q_ASSERT(listenFd_ == -1);

    const QByteArray nameUtf8 = name.toUtf8();
    if (nameUtf8.isEmpty()) {
        emit errorOccurred(QStringLiteral("empty abstract socket name"));
        return false;
    }

    // Abstract namespace names sit in sun_path[1..] with sun_path[0] == '\0'.
    // The kernel identifies them by the byte range [1, addrlen - offsetof(sun_path)),
    // so the total name must fit in (sizeof(sun_path) - 1).
    struct sockaddr_un addr;
    static constexpr size_t kMaxNameLen = sizeof(addr.sun_path) - 1;
    if (static_cast<size_t>(nameUtf8.size()) > kMaxNameLen) {
        emit errorOccurred(QStringLiteral("abstract socket name too long"));
        return false;
    }

    listenFd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (listenFd_ < 0) {
        emit errorOccurred(
            QStringLiteral("socket(AF_UNIX) failed: %1").arg(QLatin1String(std::strerror(errno))));
        return false;
    }

    std::memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    // sun_path[0] stays '\0' -> abstract namespace
    std::memcpy(addr.sun_path + 1, nameUtf8.constData(), nameUtf8.size());

    // Bind length: family (2 bytes on Linux) + null byte + name bytes
    const socklen_t addrLen
        = static_cast<socklen_t>(offsetof(struct sockaddr_un, sun_path) + 1 + nameUtf8.size());

    if (::bind(listenFd_, reinterpret_cast<struct sockaddr *>(&addr), addrLen) < 0) {
        emit errorOccurred(
            QStringLiteral("bind(%1) failed: %2").arg(name, QLatin1String(std::strerror(errno))));
        close();
        return false;
    }

    // backlog=1: we expect exactly one connection (from the daemon via ADB forward)
    if (::listen(listenFd_, 1) < 0) {
        emit errorOccurred(
            QStringLiteral("listen() failed: %1").arg(QLatin1String(std::strerror(errno))));
        close();
        return false;
    }

    qCDebug(lcAgentIpcListener) << "Listening on abstract socket" << name;

    notifier_ = new QSocketNotifier(listenFd_, QSocketNotifier::Read, this);
    connect(notifier_, &QSocketNotifier::activated, this,
            &AbstractSocketListener::handleActivation);
    return true;
}

void AbstractSocketListener::close() noexcept
{
    if (notifier_) {
        notifier_->setEnabled(false);
        delete notifier_;
        notifier_ = nullptr;
    }
    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
}

void AbstractSocketListener::handleActivation() noexcept
{
    const int acceptedFd = ::accept(listenFd_, nullptr, nullptr);
    if (acceptedFd < 0) {
        emit errorOccurred(
            QStringLiteral("accept() failed: %1").arg(QLatin1String(std::strerror(errno))));
        return;
    }

    qCDebug(lcAgentIpcListener) << "Accepted connection, fd =" << acceptedFd;

    // One connection only - close the listener before notifying, so the
    // caller's slot runs with the listener already shut down
    close();

    emit connectionAccepted(static_cast<qintptr>(acceptedFd));
}
} // namespace qtiva::agent::ipc
