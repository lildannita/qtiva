#include "AgentInitializer.hpp"

#include <QByteArray>
#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>

#include "Agent.hpp"
#include "ipc_protocol.hpp"

namespace {
void restoreLoaderVar(const char *name, const char *origName) noexcept
{
    if (qEnvironmentVariableIsSet(origName)) {
        const QByteArray original = qgetenv(origName);
        if (original.isEmpty()) {
            qunsetenv(name);
        }
        else {
            qputenv(name, original);
        }
        qunsetenv(origName);
    }
    else {
        qunsetenv(name);
    }
}

void restorePreInjectionEnv() noexcept
{
#if defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
    restoreLoaderVar("LD_PRELOAD", qtiva::ipc::env::kOrigLdPreload);
    restoreLoaderVar("LD_LIBRARY_PATH", qtiva::ipc::env::kOrigLdLibraryPath);
#elif defined(Q_OS_MACOS)
    restoreLoaderVar("DYLD_INSERT_LIBRARIES", env::kOrigDyldInsertLibs);
    restoreLoaderVar("DYLD_LIBRARY_PATH", env::kOrigDyldLibraryPath);
    restoreLoaderVar("DYLD_FRAMEWORK_PATH", env::kOrigDyldFrameworkPath);
#endif
    // TODO: expected, that for Windows injection no env vars to restore
}
} // namespace

namespace qtiva::agent {
AgentInitializer::AgentInitializer() noexcept
{
    restorePreInjectionEnv();

    if (qApp != nullptr) {
        moveToThread(qApp->thread());
    }
    QMetaObject::invokeMethod(this, "initAgent", Qt::QueuedConnection);
}

void AgentInitializer::initAgent() noexcept
{
    if (QCoreApplication::instance() == nullptr) {
        // Event loop started and then qApp went away before our queued call landed
        deleteLater();
        return;
    }
    Q_ASSERT(QThread::currentThread() == qApp->thread());

    if (!Agent::initialized()) {
        Agent::initializeAgent();
    }

    Q_ASSERT(Agent::initialized());
    this->deleteLater();
}
} // namespace qtiva::agent
