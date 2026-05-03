#include "AgentInitializer.hpp"

#include <QByteArray>
#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>

#ifdef Q_OS_ANDROID
#include <QTimer>
#endif

#include "Agent.hpp"
#include "LaunchEnv.hpp"
#include "common/ipc_protocol.hpp"

namespace {
#ifdef Q_OS_ANDROID
constexpr int kAndroidLaunchEnvMaxRetries = 100;
constexpr int kAndroidLaunchEnvRetryDelayMs = 50;
#endif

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
#if defined(Q_OS_LINUX)
    restoreLoaderVar("LD_PRELOAD", qtiva::ipc::env::kOrigLdPreload);
    restoreLoaderVar("LD_LIBRARY_PATH", qtiva::ipc::env::kOrigLdLibraryPath);
#elif defined(Q_OS_MACOS)
    restoreLoaderVar("DYLD_INSERT_LIBRARIES", qtiva::ipc::env::kOrigDyldInsertLibs);
    restoreLoaderVar("DYLD_LIBRARY_PATH", qtiva::ipc::env::kOrigDyldLibraryPath);
    restoreLoaderVar("DYLD_FRAMEWORK_PATH", qtiva::ipc::env::kOrigDyldFrameworkPath);
#endif
    // TODO: expected, that for Android and Windows injection no env vars to restore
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
        this->deleteLater();
        return;
    }
    Q_ASSERT(QThread::currentThread() == qApp->thread());

    if (Agent::initialized()) {
        // Already initialized somewhere else - we have nothing to do
        this->deleteLater();
        return;
    }

    auto launchEnv = tryReadLaunchEnv();
    if (!launchEnv.has_value()) {
#ifdef Q_OS_ANDROID
        // Activity may not be bound yet on the first call - retry with
        // a short delay before giving up
        if (androidLaunchEnvRetryCount_ < kAndroidLaunchEnvMaxRetries) {
            androidLaunchEnvRetryCount_++;
            QTimer::singleShot(kAndroidLaunchEnvRetryDelayMs, this, &AgentInitializer::initAgent);
            return;
        }
        std::fprintf(stderr,
                     "[qtiva-agent] FATAL: failed to read launch parameters (QTIVA_APP_ID, "
                     "QTIVA_IPC_SERVER_NAME, QTIVA_LAUNCH_MODE) from Intent extras after %d "
                     "retries. Aborting.\n",
                     androidLaunchEnvRetryCount_);
#else
        std::fprintf(
            stderr,
            "[qtiva-agent] FATAL: required environment variables (QTIVA_APP_ID, "
            "QTIVA_IPC_SERVER_NAME, QTIVA_LAUNCH_MODE) are not set or invalid. Aborting.\n");
#endif
        std::fflush(stderr);
        // _Exit bypasses atexit and static destructors on purpose - the
        // agent is already wired into Qt hooks and tearing down through
        // the normal path would touch state we no longer trust
        std::_Exit(9221);
    }

    Agent::initializeAgent(std::move(*launchEnv));
    Q_ASSERT(Agent::initialized());
    this->deleteLater();
}
} // namespace qtiva::agent
