#pragma once

#include <QtGlobal>
#include <QObject>

QT_BEGIN_NAMESPACE
class QSocketNotifier;
QT_END_NAMESPACE

namespace qtiva::agent::ipc {
/// Accepts a single connection on an abstract-namespace Unix domain socket.
///
/// Android does not grant the INTERNET permission to repacked APKs (we
/// deliberately avoid modifying AndroidManifest.xml). Abstract Unix
/// sockets (AF_UNIX, abstract namespace) require no permissions at all,
/// so the daemon tunnels through ADB forward into one of these.
///
/// QLocalServer gained AbstractNamespaceOption in Qt 6.2, but we need
/// to support Qt 5.15 as well, so we use raw POSIX throughout.
class AbstractSocketListener : public QObject {
    Q_OBJECT
public:
    explicit AbstractSocketListener(QObject *parent = nullptr) noexcept
        : QObject(parent)
    {
    }
    ~AbstractSocketListener() noexcept override
    {
        close();
    }

    bool listen(const QString &name) noexcept;
    void close() noexcept;

signals:
    void connectionAccepted(qintptr socketDescriptor);
    void errorOccurred(const QString &what);

private:
    void handleActivation() noexcept;

    int listenFd_ = -1;
    QSocketNotifier *notifier_ = nullptr;
};
} // namespace qtiva::agent::ipc
