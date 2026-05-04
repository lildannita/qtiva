#include "AppInstance.hpp"

#include <QJsonObject>
#include <QLoggingCategory>
#include <QProcess>
#include <QProcessEnvironment>

#include "common/ipc_protocol.hpp"
#include "ipc/IpcConnector.hpp"
#include "utils/result.hpp"

#ifdef _WIN32
#include "WindowsInjector.hpp"
#endif

Q_LOGGING_CATEGORY(lcAppInstance, "qtiva.app.instance")

namespace qtiva::app {
/// Maximum time from run() to Running state (covers process start + IPC connect + handshake).
static constexpr int kLaunchTimeoutMs = 45000;
/// Maximum time for graceful shutdown (close_app + IPC close + process exit).
static constexpr int kCloseTimeoutMs = 10000;
/// Delay before re-attempting Android IPC connection after a pre-handshake drop.
static constexpr int kAndroidRetryDelayMs = 500;

AppInstance::AppInstance(const QString &instanceId, core::LaunchInfo launchInfo,
                         QObject *parent) noexcept
    : QObject(parent)
    , instanceId_(instanceId)
    , appId_(launchInfo.appId())
    , profileKey_(launchInfo.profileKey())
    , platform_(launchInfo.platform())
{
    assert(!appId_.isEmpty());
    assert(!profileKey_.isEmpty());

    desktopLaunchCommand_ = launchInfo.desktopLaunchInfo();
    assert(desktopLaunchCommand_.has_value() || platform_ == core::Platform::Android);

    androidLaunchInfo_ = launchInfo.androidLaunchInfo();
    assert(androidLaunchInfo_.has_value() || platform_ != core::Platform::Android);

    ipcConnector_ = new ipc::IpcConnector(std::move(launchInfo), this);
    connect(ipcConnector_, &ipc::IpcConnector::agentConnected, this,
            &AppInstance::onAgentConnected);
    connect(ipcConnector_, &ipc::IpcConnector::agentConnectionError, this,
            &AppInstance::onAgentConnectionError);
    connect(ipcConnector_, &ipc::IpcConnector::agentConnectionClosed, this,
            &AppInstance::onAgentConnectionClosed);
    connect(ipcConnector_, &ipc::IpcConnector::agentMessageReceived, this,
            &AppInstance::onAgentMessageReceived);

    launchTimer_.setSingleShot(true);
    connect(&launchTimer_, &QTimer::timeout, this, &AppInstance::onLaunchTimeout);

    closeTimer_.setSingleShot(true);
    connect(&closeTimer_, &QTimer::timeout, this, &AppInstance::onCloseTimeout);
}

AppInstance::~AppInstance() noexcept
{
    if (state_ != State::Closed && state_ != State::Failed) {
        // Ensure cleanup even if the caller forgot to close us.
        // Use forceClose logic inline (cannot emit signals from destructor).
        launchTimer_.stop();
        closeTimer_.stop();
        if (ipcConnector_) {
            ipcConnector_->forceStop();
        }
        if (isProcessRunning()) {
            killProcess();
        }
        cleanupAndroid();
    }
}

void AppInstance::run() noexcept
{
    launchTimer_.start(kLaunchTimeoutMs);

    switch (platform_) {
    case core::Platform::Linux:
    case core::Platform::MacOS: {
        assert(process_ == nullptr);
        assert(desktopLaunchCommand_.has_value());
        process_ = new QProcess(this);

        connect(process_, &QProcess::started, this, &AppInstance::onProcessStarted);
        connect(process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
                &AppInstance::onProcessFinished);
        connect(process_, &QProcess::errorOccurred, this, &AppInstance::onProcessError);
        connect(process_, &QProcess::readyReadStandardOutput, this, [this] {
            if (process_) {
                emit processOutput(QString::fromLocal8Bit(process_->readAllStandardOutput()));
            }
        });
        connect(process_, &QProcess::readyReadStandardError, this, [this] {
            if (process_) {
                emit processOutput(QString::fromLocal8Bit(process_->readAllStandardError()));
            }
        });

        QProcessEnvironment env;
        const auto envRaw = desktopLaunchCommand_->env();
        const auto envLen = envRaw.size();
        for (size_t i = 0; i < envLen; i++) {
            const auto envPair = envRaw.data_at(i);
            env.insert(envPair.first, envPair.second);
        }
        process_->setProcessEnvironment(env);

        const auto rawWorkingDir = desktopLaunchCommand_->workingDir();
        if (rawWorkingDir.has_value()) {
            process_->setWorkingDirectory(*rawWorkingDir);
        }

        QStringList args;
        const auto argsLen = desktopLaunchCommand_->argsLen();
        for (size_t i = 0; i < argsLen; i++) {
            args.push_back(desktopLaunchCommand_->argAt(i));
        }

        const auto executable = desktopLaunchCommand_->executable();
        qCInfo(lcAppInstance) << "Starting" << executable << "with args" << args;
        state_ = State::Starting;
        process_->start(executable, args);
        return;
    }
    case core::Platform::Windows: {
#ifdef _WIN32
        assert(winInjector_ == nullptr);
        assert(desktopLaunchCommand_.has_value());
        winInjector_ = new WindowsInjector(this);

        connect(winInjector_, &WindowsInjector::started, this, &AppInstance::onProcessStarted);
        connect(winInjector_, &WindowsInjector::finished, this, &AppInstance::onProcessFinished);
        connect(winInjector_, &WindowsInjector::errorOccurred, this, &AppInstance::onProcessError);
        connect(winInjector_, &WindowsInjector::readyReadStandardOutput, this, [this] {
            if (winInjector_) {
                emit processOutput(QString::fromLocal8Bit(winInjector_->readAllStandardOutput()));
            }
        });
        connect(winInjector_, &WindowsInjector::readyReadStandardError, this, [this] {
            if (winInjector_) {
                emit processOutput(QString::fromLocal8Bit(winInjector_->readAllStandardError()));
            }
        });

        QProcessEnvironment env;
        const auto envRaw = desktopLaunchCommand_->env();
        const auto envLen = envRaw.size();
        for (size_t i = 0; i < envLen; i++) {
            const auto envPair = envRaw.data_at(i);
            env.insert(envPair.first, envPair.second);
        }

        QString workingDir;
        const auto rawWorkingDir = desktopLaunchCommand_->workingDir();
        if (rawWorkingDir.has_value()) {
            workingDir = *rawWorkingDir;
        }

        QStringList args;
        const auto argsLen = desktopLaunchCommand_->argsLen();
        for (size_t i = 0; i < argsLen; i++) {
            args.push_back(desktopLaunchCommand_->argAt(i));
        }

        const auto executable = desktopLaunchCommand_->executable();
        const auto agentLib = desktopLaunchCommand_->agentLibPath();
        if (!agentLib.has_value()) {
            qCCritical(lcAppInstance)
                << "Windows launch missing agent_lib_path for" << instanceId_;
            state_ = State::Failed;
            launchTimer_.stop();
            emit launchFailed(tr("Windows launch is missing the agent DLL path"));
            return;
        }

        qCInfo(lcAppInstance) << "Starting" << executable << "with args" << args
                              << "and agent" << *agentLib;
        state_ = State::Starting;
        winInjector_->launch(executable, args, env, workingDir, *agentLib);
#else
        Q_UNREACHABLE();
#endif
        return;
    }
    case core::Platform::Android: {
        // Android app is already running (launched by Rust before AppInstance creation).
        // We only need to establish the IPC connection.
        state_ = State::WaitingForAgent;
        startIpcConnector();
        return;
    }
    }
}

void AppInstance::close() noexcept
{
    if (state_ == State::Closing || state_ == State::Closed || state_ == State::Failed) {
        return;
    }

    qCInfo(lcAppInstance) << "Closing instance" << instanceId_;
    launchTimer_.stop();
    state_ = State::Closing;
    closeTimer_.start(kCloseTimeoutMs);

    // Ask the agent to initiate a clean Qt shutdown (QCoreApplication::quit).
    // The process should then exit on its own with code 0.
    // terminate() below is the fallback in case the agent doesn't respond.
    if (ipcStarted_) {
        ipcConnector_->sendMessage(
            QJsonObject{ { QLatin1String(ipc::key::kType), QLatin1String(ipc::msg::kCloseApp) } });
        ipcConnector_->stop();
    }
    else {
        ipcClosed_ = true;
    }

    if (!isProcessRunning()) {
        processClosed_ = true;
    }
    checkCloseComplete();
}

void AppInstance::forceClose() noexcept
{
    if (state_ == State::Closed) {
        return;
    }

    qCInfo(lcAppInstance) << "Force-closing instance" << instanceId_;
    launchTimer_.stop();
    closeTimer_.stop();

    if (ipcConnector_) {
        ipcConnector_->forceStop();
    }
    if (isProcessRunning()) {
        killProcess();
    }
    cleanupAndroid();

    ipcClosed_ = true;
    processClosed_ = true;
    state_ = State::Closed;
    emit closed();
}

bool AppInstance::sendMessage(const QJsonObject &message) noexcept
{
    if (state_ != State::Running || !ipcConnector_) {
        return false;
    }
    return ipcConnector_->sendMessage(message);
}

void AppInstance::onAgentConnected() noexcept
{
    if (state_ != State::WaitingForAgent) {
        return;
    }

    qCInfo(lcAppInstance) << "Agent IPC connected for" << instanceId_ << "- awaiting handshake";
    state_ = State::WaitingForHandshake;
}

void AppInstance::onAgentConnectionError(const QString &error) noexcept
{
    if (state_ == State::Closing || state_ == State::Closed || state_ == State::Failed) {
        return;
    }

    qCWarning(lcAppInstance) << "Agent connection error for" << instanceId_ << ":" << error;

    if (state_ == State::Starting || state_ == State::WaitingForAgent
        || state_ == State::WaitingForHandshake) {

        // Android cold-start race: the host adb-server accepts our TCP
        // connection immediately, but if the agent inside the AUT has not yet
        // bound the abstract socket, adb closes the tunneled connection right
        // after - which arrives here as "remote host closed". Retry on a
        // delay; the launch-phase umbrella (launchTimer_) caps the total wait.
        if (platform_ == core::Platform::Android && launchTimer_.isActive()) {
            qCDebug(lcAppInstance) << "Android IPC dropped pre-handshake for" << instanceId_
                                   << "- scheduling retry in" << kAndroidRetryDelayMs << "ms";
            // De-escalate from Handshake back to WaitingForAgent: the previous
            // TCP attempt is gone, we are again waiting for a fresh connect.
            state_ = State::WaitingForAgent;
            // The IpcConnection tied to the dropped socket will be cleaned up
            // by the connector's own forceStop, which fires synchronously
            // after this slot returns. The subsequent agentConnectionClosed
            // signal will set ipcClosed_ = true; reset it so a later close()
            // still drives a clean shutdown of the new connection.
            QTimer::singleShot(kAndroidRetryDelayMs, this, [this]() {
                if (state_ != State::WaitingForAgent || !launchTimer_.isActive()) {
                    return;
                }
                ipcClosed_ = false;
                if (!ipcConnector_->restart()) {
                    qCWarning(lcAppInstance) << "IPC restart failed for" << instanceId_;
                    onLaunchTimeout();
                }
            });
            return;
        }

        // Launch failure: agent never fully connected.
        launchTimer_.stop();
        ipcConnector_->forceStop();
        ipcClosed_ = true;

        if (isProcessRunning()) {
            killProcess();
        }
        processClosed_ = true;
        cleanupAndroid();

        state_ = State::Failed;
        emit launchFailed(error);
        return;
    }

    if (state_ == State::Running) {
        // IPC lost during operation. Interpretation depends on whether the
        // agent explicitly announced its closure via kAgentClosing:
        //
        //  - agentClosingReceived_ == true: the agent told us it was about to
        //    exit. The disconnect is expected. Treat as graceful close.
        //    (Primary path on Android where there is no QProcess to inspect.)
        //
        //  - agentClosingReceived_ == false: we don't know why the IPC broke.
        //    On desktop we wait for onProcessFinished to decide based on exit
        //    code. On Android we have no fallback and must report critical.
        //
        // In all cases do NOT terminate the process - if it's already exiting
        // on its own we must not interfere with its exit code.
        ipcConnector_->forceStop();
        ipcClosed_ = true;

        state_ = State::Closing;
        closeTimer_.start(kCloseTimeoutMs);

        if (agentClosingReceived_) {
            qCInfo(lcAppInstance) << "Expected graceful close for" << instanceId_;
            if (platform_ == core::Platform::Android) {
                // No QProcess on Android - complete the close immediately
                processClosed_ = true;
                cleanupAndroid();
                closeTimer_.stop();
                state_ = State::Closed;
                emit closed();
                return;
            }
            // Desktop: wait for onProcessFinished (exit code will be ignored
            // because agentClosingReceived_ is the authoritative signal)
            if (!isProcessRunning()) {
                processClosed_ = true;
                closeTimer_.stop();
                cleanupAndroid();
                state_ = State::Closed;
                emit closed();
            }
            return;
        }

        // Unannounced disconnect - this might be a crash
        pendingIpcError_ = error;
        if (platform_ == core::Platform::Android) {
            // No QProcess on Android - no way to verify, treat as critical
            processClosed_ = true;
            cleanupAndroid();
            closeTimer_.stop();
            state_ = State::Failed;
            emit criticalError(error);
            return;
        }
        if (!isProcessRunning()) {
            // Process already gone, no known exit code - conservatively critical
            processClosed_ = true;
            closeTimer_.stop();
            state_ = State::Failed;
            emit criticalError(error);
            return;
        }
        // Desktop: process still running, wait for onProcessFinished
    }
}

void AppInstance::onAgentConnectionClosed() noexcept
{
    ipcClosed_ = true;

    if (state_ == State::Closing) {
        checkCloseComplete();
    }
}

void AppInstance::onAgentMessageReceived(const QJsonObject &message) noexcept
{
    const auto type = message.value(QLatin1String(ipc::key::kType)).toString();

    if (state_ == State::WaitingForHandshake) {
        if (type != QLatin1String(ipc::msg::kAgentHello)) {
            qCWarning(lcAppInstance)
                << "Unexpected message during handshake for" << instanceId_ << "type:" << type;
            return;
        }

        qCInfo(lcAppInstance) << "Agent hello from" << instanceId_
                              << "pid:" << message.value(QLatin1String(ipc::key::kPid)).toInt();

        // Acknowledge the hello so the agent stops resending
        const bool sent = ipcConnector_->sendMessage(QJsonObject{
            { QLatin1String(ipc::key::kType), QLatin1String(ipc::msg::kDaemonHello) } });
        if (!sent) {
            qCWarning(lcAppInstance) << "Failed to send daemon_hello for" << instanceId_;
            launchTimer_.stop();
            ipcConnector_->forceStop();
            ipcClosed_ = true;

            if (isProcessRunning()) {
                killProcess();
            }
            processClosed_ = true;
            cleanupAndroid();

            state_ = State::Failed;
            emit launchFailed(tr("Failed to complete handshake with agent"));
            return;
        }

        launchTimer_.stop();
        state_ = State::Running;
        emit agentConnected();
        return;
    }

    if (state_ != State::Running) {
        return;
    }

    // Ignore late hello messages after Running
    if (type == QLatin1String(ipc::msg::kAgentHello)) {
        return;
    }

    if (type == QLatin1String(ipc::msg::kAgentClosing)) {
        qCInfo(lcAppInstance) << "Agent announced closing for" << instanceId_;
        agentClosingReceived_ = true;
        return;
    }

    // All other messages are forwarded to AppManager for dispatch
    emit agentMessage(message);
}

void AppInstance::onProcessStarted() noexcept
{
    if (state_ != State::Starting) {
        return;
    }

    qint64 pid = 0;
    switch (platform_) {
        switch (platform_) {
        case core::Platform::Linux:
        case core::Platform::MacOS: {
#ifndef _WIN32
            Q_ASSERT(process_ != nullptr);
            pid = process_->processId();
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Windows: {
#ifdef _WIN32
            Q_ASSERT(winInjector_ != nullptr);
            pid = winInjector_->processId();
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Android:
        default:
            Q_UNREACHABLE();
        }
    }

    qCInfo(lcAppInstance) << "Process started for" << instanceId_
                          << "pid:" << pid;
    state_ = State::WaitingForAgent;
    startIpcConnector();
}

void AppInstance::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) noexcept
{
    qCInfo(lcAppInstance) << "Process finished for" << instanceId_ << "exitCode:" << exitCode
                          << "status:" << exitStatus;
    processClosed_ = true;

    if (state_ == State::Closing) {
        // Three sub-cases:
        //   - pendingIpcError_ empty: close() was called explicitly. Success.
        //   - agentClosingReceived_: agent announced graceful close. Trust it
        //     regardless of exit code (post-close cleanup issues are noise).
        //   - Otherwise: closing was triggered by an IPC error without an
        //     announcement. Exit code decides.
        if (!pendingIpcError_.isEmpty() && !agentClosingReceived_
            && (exitCode != 0 || exitStatus == QProcess::CrashExit)) {
            closeTimer_.stop();
            cleanupAndroid();
            state_ = State::Failed;
            emit criticalError(pendingIpcError_);
            return;
        }
        checkCloseComplete();
        return;
    }

    if (state_ == State::Starting || state_ == State::WaitingForAgent
        || state_ == State::WaitingForHandshake) {
        // Process exited before agent handshake completed - launch failure
        launchTimer_.stop();
        ipcConnector_->forceStop();
        ipcClosed_ = true;
        cleanupAndroid();

        state_ = State::Failed;
        emit launchFailed(tr("Application exited during startup (exit code: %1)").arg(exitCode));
        return;
    }

    if (state_ == State::Running) {
        // Process is already dead - force-close IPC
        ipcConnector_->forceStop();
        ipcClosed_ = true;

        if (exitCode != 0 || exitStatus == QProcess::CrashExit) {
            // Critical error: application crashed or exited with error
            state_ = State::Failed;
            emit criticalError(tr("Application exited unexpectedly (exit code: %1)").arg(exitCode));
            return;
        }

        // Application closed on its own with exit code 0 (e.g. user closed the window from inside
        // the AUT)
        state_ = State::Closed;
        emit closed();
    }
}

void AppInstance::onProcessError() noexcept
{
    if (state_ == State::Closing || state_ == State::Closed || state_ == State::Failed) {
        return;
    }

    QString error;
    switch (platform_) {
        switch (platform_) {
        case core::Platform::Linux:
        case core::Platform::MacOS: {
#ifndef _WIN32
            if (process_) {
                error = process_->errorString();
            }
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Windows: {
#ifdef _WIN32
            if (winInjector_) {
                error = winInjector_->errorString();
            }
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Android:
        default:
            Q_UNREACHABLE();
        }
    }
    if (error.isEmpty()) {
        error = tr("Unknown process error");
    }
    qCWarning(lcAppInstance) << "Process error for" << instanceId_ << ":" << error;

    if (state_ == State::Starting) {
        // Failed to start the process at all
        launchTimer_.stop();
        ipcClosed_ = true; // IPC was not started yet
        processClosed_ = true;
        cleanupAndroid();

        state_ = State::Failed;
        emit launchFailed(error);
        return;
    }

    // For WaitingForAgent and Running states QProcess::errorOccurred is followed
    // by QProcess::finished, so we let onProcessFinished handle those.
}

void AppInstance::onLaunchTimeout() noexcept
{
    qCWarning(lcAppInstance) << "Launch timeout for" << instanceId_ << "in state"
                             << static_cast<int>(state_);

    ipcConnector_->forceStop();
    ipcClosed_ = true;

    if (isProcessRunning()) {
        killProcess();
    }
    processClosed_ = true;
    cleanupAndroid();

    state_ = State::Failed;
    emit launchFailed(tr("Application launch timed out"));
}

void AppInstance::onCloseTimeout() noexcept
{
    qCWarning(lcAppInstance) << "Close timeout for" << instanceId_ << "- forcing shutdown";

    // If closing was triggered by an IPC error and the process never exited,
    // this is a real critical failure - report it before force-killing
    if (!pendingIpcError_.isEmpty()) {
        if (ipcConnector_) {
            ipcConnector_->forceStop();
        }
        if (isProcessRunning()) {
            killProcess();
        }
        cleanupAndroid();
        ipcClosed_ = true;
        processClosed_ = true;
        state_ = State::Failed;
        emit criticalError(pendingIpcError_);
        return;
    }

    forceClose();
}

void AppInstance::startIpcConnector() noexcept
{
    assert(ipcConnector_ != nullptr);
    if (!ipcConnector_->start()) {
        launchTimer_.stop();
        ipcClosed_ = true;

        if (isProcessRunning()) {
            killProcess();
        }
        processClosed_ = true;
        cleanupAndroid();

        state_ = State::Failed;
        emit launchFailed(tr("Failed to start IPC connector"));
        return;
    }
    ipcStarted_ = true;
}

void AppInstance::checkCloseComplete() noexcept
{
    if (state_ != State::Closing) {
        return;
    }

    bool done = ipcClosed_;
    if (platform_ != core::Platform::Android) {
        done = done && processClosed_;
    }

    if (done) {
        closeTimer_.stop();
        cleanupAndroid();
        state_ = State::Closed;
        emit closed();
    }
}

void AppInstance::cleanupAndroid() noexcept
{
    if (platform_ != core::Platform::Android) {
        return;
    }
    assert(androidLaunchInfo_.has_value());
    qCInfo(lcAppInstance) << "Closing Android app for" << instanceId_;
    auto closeRaw = androidLaunchInfo_->close();
    if (core::hasError(closeRaw)) {
        auto err = core::takeError(std::move(closeRaw));
        qCWarning(lcAppInstance) << "Failed to close Android app:" << err.display();
    }
}

QString AppInstance::platformIconPath() const noexcept
{
    switch (platform_) {
    case core::Platform::Linux:
        return QStringLiteral(":/icons/linux.svg");
    case core::Platform::MacOS:
        return QStringLiteral(":/icons/macos.svg");
    case core::Platform::Windows:
        return QStringLiteral(":/icons/windows.svg");
    case core::Platform::Android:
        return QStringLiteral(":/icons/android.svg");
    }
    Q_UNREACHABLE();
}

QString AppInstance::platformDisplayName() const noexcept
{
    switch (platform_) {
    case core::Platform::Linux:
        return QStringLiteral("Linux");
    case core::Platform::MacOS:
        return QStringLiteral("macOS");
    case core::Platform::Windows:
        return QStringLiteral("Windows");
    case core::Platform::Android:
        return QStringLiteral("Android");
    }
    Q_UNREACHABLE();
}

bool AppInstance::isProcessRunning() const noexcept
{
    switch (platform_) {
        switch (platform_) {
        case core::Platform::Linux:
        case core::Platform::MacOS: {
#ifndef _WIN32
            if (process_ && process_->state() != QProcess::NotRunning) {
                return true;
            }
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Windows: {
#ifdef _WIN32
            if (winInjector_ && winInjector_->isRunning()) {
                return true;
            }
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Android:
        default:
            Q_UNREACHABLE();
        }
    }
    return false;
}

void AppInstance::killProcess() noexcept
{
    switch (platform_) {
        switch (platform_) {
        case core::Platform::Linux:
        case core::Platform::MacOS: {
#ifndef _WIN32
            if (process_ && process_->state() != QProcess::NotRunning) {
                process_->kill();
                process_->waitForFinished(3000);
            }
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Windows: {
#ifdef _WIN32
            if (winInjector_ && winInjector_->isRunning()) {
                winInjector_->stop();
            }
#else
            Q_UNREACHABLE();
#endif
            break;
        }
        case core::Platform::Android:
        default:
            Q_UNREACHABLE();
        }
    }
}

} // namespace qtiva::app
