#include "AppManager.hpp"

#include <QJsonObject>
#include <QLoggingCategory>

#include "common/ipc_protocol.hpp"
#include "AppInstance.hpp"
#include "utils/result.hpp"
#include "utils/user_log.hpp"

Q_LOGGING_CATEGORY(lcAppMgr, "qtiva.app.manager")

namespace qtiva::app {
static constexpr int kForceCloseTimeoutMs = 15000;

AppManager::AppManager(core::Session &session, QObject *parent) noexcept
    : QObject(parent)
    , session_(session)
    , logAppOutput_(session_.appLoggingEnabled())
{
    forceCloseTimer_.setSingleShot(true);
    connect(&forceCloseTimer_, &QTimer::timeout, this, &AppManager::onForceCloseTimeout);
}

AppManager::~AppManager()
{
    forceCloseTimer_.stop();
    forceCloseAll();
}

bool AppManager::launchApp(const QString &appId, const QString &profileKey,
                           const QString &instanceId, std::optional<int> timeoutMs) noexcept
{
    if (shuttingDown_) {
        emit appLaunchFailed(instanceId, tr("Cannot launch: shutdown in progress"));
        return false;
    }

    if (isInstanceIdUsed(instanceId)) {
        emit appLaunchFailed(instanceId, tr("Instance ID '%1' is already in use").arg(instanceId));
        return false;
    }

    auto launchRaw = session_.launch(appId, profileKey);
    if (core::hasError(launchRaw)) {
        auto err = core::takeError(std::move(launchRaw));
        emit appLaunchFailed(instanceId, err.display());
        return false;
    }

    auto launchInfo = core::takeValue(std::move(launchRaw));
    auto *instance = new AppInstance(instanceId, std::move(launchInfo), this);
    wireInstance(instanceId, instance);
    instances_.insert(instanceId, instance);
    // The record panel offers the ID of a closed app again
    terminalStates_.remove(instanceId);

    qCInfo(lcAppMgr) << "Launching" << appId << "profile" << profileKey << "as" << instanceId;
    emit appLaunchStarted(instanceId);
    instance->run(timeoutMs);
    return true;
}

void AppManager::closeApp(const QString &instanceId, std::optional<int> timeoutMs) noexcept
{
    auto *instance = instances_.value(instanceId, nullptr);
    if (!instance) {
        return;
    }
    closeRequested_.insert(instanceId);
    instance->close(timeoutMs);
}

void AppManager::closeAll(std::optional<int> timeoutMs) noexcept
{
    if (instances_.isEmpty()) {
        emit allAppsClosed();
        return;
    }
    const auto keys = instances_.keys();
    for (const auto &id : keys) {
        closeApp(id, timeoutMs);
    }
}

void AppManager::forceCloseAll() noexcept
{
    forceCloseTimer_.stop();
    // Collect values first - forceClose() emits closed() synchronously,
    // which triggers removeInstance() and mutates instances_.
    const auto snapshot = instances_.values();
    for (const auto &id : instances_.keys()) {
        closeRequested_.insert(id);
    }
    for (auto *instance : snapshot) {
        instance->forceClose();
    }
}

bool AppManager::sendMessage(const QString &instanceId, const QJsonObject &message) noexcept
{
    auto *instance = instances_.value(instanceId, nullptr);
    if (!instance) {
        return false;
    }
    return instance->sendMessage(message);
}

bool AppManager::isInstanceIdUsed(const QString &instanceId) const noexcept
{
    return instances_.contains(instanceId);
}

int AppManager::instanceCount() const noexcept
{
    return instances_.size();
}

AppInstance *AppManager::instance(const QString &instanceId) const noexcept
{
    return instances_.value(instanceId, nullptr);
}

void AppManager::wireInstance(const QString &instanceId, AppInstance *instance) noexcept
{
    assert(instance != nullptr);
    assert(!instanceId.isEmpty());
    connect(instance, &AppInstance::agentConnected, this,
            [this, instanceId] { emit appAgentConnected(instanceId); });
    connect(instance, &AppInstance::closed, this,
            [this, instanceId] { onInstanceClosed(instanceId); });
    connect(instance, &AppInstance::launchFailed, this, [this, instanceId](const QString &error) {
        onInstanceLaunchFailed(instanceId, error);
    });
    connect(instance, &AppInstance::criticalError, this, [this, instanceId](const QString &error) {
        onInstanceCriticalError(instanceId, error);
    });
    connect(instance, &AppInstance::agentMessage, this,
            [this, instanceId](const QJsonObject &msg) { emit appAgentMessage(instanceId, msg); });

    if (logAppOutput_) {
        connect(instance, &AppInstance::processOutput, this,
                [this, instanceId](const QString &output) {
                    auto *instance = instances_.value(instanceId, nullptr);
                    assert(instance != nullptr);
                    const auto &appId = instance ? instance->appId() : instanceId;
                    const auto lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                    for (const auto &line : lines) {
                        utils::log::appLine(appId, line);
                    }
                });
    }
}

void AppManager::broadcastMessage(const QJsonObject &message,
                                  std::optional<QString> exceptInstance) noexcept
{
    for (auto it = instances_.keyValueBegin(), end = instances_.keyValueEnd(); it != end; ++it) {
        if (exceptInstance.has_value() && it->first == *exceptInstance) {
            continue;
        }
        auto *instance = it->second;
        assert(instance != nullptr);
        if (instance) {
            instance->sendMessage(message); // Ignore the failed message sending
        }
    }
}

void AppManager::onInstanceLaunchFailed(const QString &instanceId, const QString &error) noexcept
{
    qCWarning(lcAppMgr) << "Launch failed for" << instanceId << ":" << error;
    updateTerminalState(instanceId, false, error);
    removeInstance(instanceId);
    emit appLaunchFailed(instanceId, error);

    if (shuttingDown_) {
        emitAllClosedIfEmpty();
    }
}

void AppManager::onInstanceCriticalError(const QString &instanceId, const QString &error) noexcept
{
    qCCritical(lcAppMgr) << "Critical error for" << instanceId << ":" << error;

    if (shuttingDown_) {
        // Already shutting down - just let the existing flow handle it
        return;
    }
    shuttingDown_ = true;
    updateTerminalState(instanceId, false, error);

    emit appCriticalError(instanceId, error);

    // The offending instance is already handling its own cleanup:
    //   - process crash  -> state = Failed  (process dead, IPC force-closed)
    //   - IPC error      -> state = Closing (process being terminated gracefully)
    // If it reached Failed, remove it now (it won't emit closed()).
    auto *offending = instances_.value(instanceId, nullptr);
    if (offending && offending->isFailed()) {
        removeInstance(instanceId);
    }

    // Gracefully close all other active instances.
    const auto ids = instances_.keys();
    for (const auto &id : ids) {
        if (id == instanceId) {
            continue;
        }
        closeApp(id);
    }

    forceCloseTimer_.start(kForceCloseTimeoutMs);
    emitAllClosedIfEmpty();
}

void AppManager::onInstanceClosed(const QString &instanceId) noexcept
{
    qCInfo(lcAppMgr) << "Instance closed:" << instanceId;
    const auto *instance = instances_.value(instanceId, nullptr);
    Q_ASSERT_X(instance != nullptr, "AppManager::onInstanceClosed", "closed() emitted twice");
    const auto closeError = instance != nullptr ? instance->closeError() : QString();
    updateTerminalState(instanceId, closeError.isEmpty(), closeError);
    removeInstance(instanceId);
    emit appClosed(instanceId);
    emitAllClosedIfEmpty();
}

void AppManager::onForceCloseTimeout() noexcept
{
    qCWarning(lcAppMgr) << "Force-close timeout - killing remaining instances";
    forceCloseAll();
}

void AppManager::removeInstance(const QString &instanceId) noexcept
{
    auto it = instances_.find(instanceId);
    if (it == instances_.end()) {
        return;
    }
    (*it)->deleteLater();
    instances_.erase(it);
}

void AppManager::emitAllClosedIfEmpty() noexcept
{
    if (instances_.isEmpty()) {
        forceCloseTimer_.stop();
        emit allAppsClosed();
    }
}

void AppManager::pauseApp(const QString &instanceId) noexcept
{
    auto *instance = instances_.value(instanceId, nullptr);
    assert(instance != nullptr);
    if (!instance || !instance->isRunning() || instance->isPaused()) {
        return;
    }

    const auto msg = QJsonObject{ { QLatin1String(ipc::key::kType),
                                    QLatin1String(ipc::msg::kPauseRecording) } };
    if (instance->sendMessage(msg)) {
        instance->setPaused(true);
    }
    // TODO: уведомлять, если не получилось
}

void AppManager::resumeApp(const QString &instanceId) noexcept
{
    auto *instance = instances_.value(instanceId, nullptr);
    assert(instance != nullptr);
    if (!instance || !instance->isRunning() || !instance->isPaused()) {
        return;
    }
    const auto msg = QJsonObject{ { QLatin1String(ipc::key::kType),
                                    QLatin1String(ipc::msg::kResumeRecording) } };
    if (instance->sendMessage(msg)) {
        instance->setPaused(false);
    }
    // TODO: уведомлять, если не получилось
}

void AppManager::pauseOrResumeAll(bool isResume) noexcept
{
    const auto keys = instances_.keys();
    for (const auto &id : keys) {
        if (isResume) {
            resumeApp(id);
        }
        else {
            pauseApp(id);
        }
    }
}

bool AppManager::allPaused() const noexcept
{
    if (instances_.isEmpty()) {
        return false;
    }
    for (const auto *instance : instances_) {
        if (instance->isRunning() && !instance->isPaused()) {
            return false;
        }
    }
    return true;
}

bool AppManager::allRecording() const noexcept
{
    if (instances_.isEmpty()) {
        return true;
    }
    for (const auto *instance : instances_) {
        if (instance->isRunning() && instance->isPaused()) {
            return false;
        }
    }
    return true;
}

std::optional<AppManager::TerminalState>
AppManager::terminalState(const QString &instanceId) const noexcept
{
    auto it = terminalStates_.find(instanceId);
    if (it == terminalStates_.end()) {
        return std::nullopt;
    }
    return *it;
}

void AppManager::updateTerminalState(const QString &instanceId, bool isOk,
                                     const QString &error) noexcept
{
    const auto closeRequested = closeRequested_.erase(instanceId) > 0;
    if (!terminalStates_.contains(instanceId)) {
        terminalStates_.insert(instanceId, TerminalState{ isOk, closeRequested, error });
    }
}
} // namespace qtiva::app
