#include "ScriptRunner.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QTimer>
#include <QUrl>

#include <limits>

#include "PlaybackError.hpp"
#include "JsBridge.hpp"
#include "app/AppInstance.hpp"
#include "common/change_type.hpp"
#include "common/ipc_protocol.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "utils/user_log.hpp"

namespace qtiva::playback {
static constexpr int kIPCHandleAddonMs = 1000;
static constexpr int kAppClosedGraceMs = 200;

ScriptRunner::ScriptRunner(core::Session &session) noexcept
    : session_(session)
    , appManager_(session)
    , showElapsed_(session.showElapsed())
    , defaultTimeoutMs_(static_cast<int>(session_.defaultTimeoutMs()))
    , stepDelayMs_(static_cast<int>(session_.stepDelayMs()))
{
}

ScriptRunner::~ScriptRunner() noexcept
{
    for (const auto &[name, value] : savedEnv_) {
        const auto rawName = name.toUtf8();
        if (value.has_value()) {
            qputenv(rawName.constData(), *value);
        }
        else {
            qunsetenv(rawName.constData());
        }
    }
}

JsOptError ScriptRunner::changeEnv(const QString &name,
                                   const std::optional<QString> &value) noexcept
{
    // The same prefix is reserved in "env" of the config
    if (name.startsWith(QLatin1String("QTIVA_"))) {
        return QCoreApplication::translate("ScriptRunner",
                                           "Variable '%1' is reserved: it starts with QTIVA_")
            .arg(name);
    }

    const auto rawName = name.toUtf8();
    savedEnv_.try_emplace(name, qEnvironmentVariableIsSet(rawName.constData())
                                    ? std::optional<QByteArray>(qgetenv(rawName.constData()))
                                    : std::nullopt);
    const auto isChanged = value.has_value() ? qputenv(rawName.constData(), value->toLocal8Bit())
                                             : qunsetenv(rawName.constData());
    if (!isChanged) {
        return QCoreApplication::translate("ScriptRunner",
                                           "Failed to change environment variable '%1'")
            .arg(name);
    }
    return std::nullopt;
}

void ScriptRunner::pauseForObserver() noexcept
{
    if (stepDelayMs_ <= 0) {
        return;
    }
    // The event loop keeps running: the daemon still sees IPC and app events
    QEventLoop loop;
    QTimer::singleShot(stepDelayMs_, &loop, &QEventLoop::quit);
    loop.exec();
}

bool ScriptRunner::runScript(const QString &path) noexcept
{
    // Just for double check, that ScriptRunner lives only for one script
    Q_ASSERT(!used_);
    used_ = true;

    Q_ASSERT(!path.isEmpty());
    report_.scriptPath = path;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        report_.error = file.errorString();
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    registerApi();
    // evaluate() returns a thrown value and the last value of the script alike, and Qt 5 has no
    // other sign of an exception. So the last value is ours: any other one was thrown. A
    // declaration comes first, it cannot complete a statement cut off at the end of the script
    const auto scriptEnd = QStringLiteral("qtiva-script-end");
    const auto result = engine_.evaluate(
        QString::fromUtf8(file.readAll())
            + QStringLiteral("\nconst __qtivaScriptEnd = '%1';\n__qtivaScriptEnd;").arg(scriptEnd),
        path);
    report_.elapsedMs = timer.elapsed();
    if (!result.isString() || result.toString() != scriptEnd) {
        report_.success = false;
        report_.error = result.isError()
                            ? result.toString()
                            : QCoreApplication::translate("ScriptRunner", "Uncaught exception: %1")
                                  .arg(result.toString());
        // A frame a line, "<function>@<url>:<line>", the innermost first. The lineNumber of the
        // error is of no use: for a qtiva command it is a line of the prelude
        const auto frames
            = result.property(QStringLiteral("stack")).toString().split(QLatin1Char('\n'));
        const QString scriptMark
            = QLatin1Char('@') + QUrl::fromLocalFile(path).toString() + QLatin1Char(':');
        for (const auto &frame : frames) {
            const auto at = frame.indexOf(scriptMark);
            if (at < 0) {
                continue;
            }
            const auto line = frame.mid(at + scriptMark.size()).toInt();
            if (report_.errorLine == 0) {
                report_.errorLine = line;
            }
            else {
                report_.callerLine = line;
            }
        }
        // The script caught the error of the step and failed later with another one
        if (report_.failedStep.has_value()
            && report_.failedStep->error != result.property(QStringLiteral("message")).toString()) {
            report_.failedStep.reset();
        }
        finalizeActiveHandles();
        return false;
    }

    auto closeResult = finalizeActiveHandles();
    if (closeResult.has_value()) {
        report_.success = false;
        report_.error = std::move(*closeResult);
        report_.failedStep.reset();
        return false;
    }

    report_.success = true;
    return true;
}

void ScriptRunner::registerApi() noexcept
{
    auto *bridge = new JsBridge(*this);
    auto bridgeObj = engine_.newQObject(bridge);
    engine_.globalObject().setProperty(QStringLiteral("__qtiva"), bridgeObj);

    auto mouseButton = engine_.newObject();
    mouseButton.setProperty(QStringLiteral("NoButton"), int(Qt::NoButton));
    mouseButton.setProperty(QStringLiteral("LeftButton"), int(Qt::LeftButton));
    mouseButton.setProperty(QStringLiteral("RightButton"), int(Qt::RightButton));
    mouseButton.setProperty(QStringLiteral("MiddleButton"), int(Qt::MiddleButton));
    mouseButton.setProperty(QStringLiteral("BackButton"), int(Qt::BackButton));
    mouseButton.setProperty(QStringLiteral("ForwardButton"), int(Qt::ForwardButton));
    engine_.globalObject().setProperty(QStringLiteral("MouseButton"), mouseButton);

    auto changeType = engine_.newObject();
    changeType.setProperty(QStringLiteral("Up"), int(common::ChangeType::Up));
    changeType.setProperty(QStringLiteral("DblUp"), int(common::ChangeType::DblUp));
    changeType.setProperty(QStringLiteral("Down"), int(common::ChangeType::Down));
    changeType.setProperty(QStringLiteral("DblDown"), int(common::ChangeType::DblDown));
    changeType.setProperty(QStringLiteral("SingleStepAdd"), int(common::ChangeType::SingleStepAdd));
    changeType.setProperty(QStringLiteral("SingleStepSub"), int(common::ChangeType::SingleStepSub));
    changeType.setProperty(QStringLiteral("PageStepAdd"), int(common::ChangeType::PageStepAdd));
    changeType.setProperty(QStringLiteral("PageStepSub"), int(common::ChangeType::PageStepSub));
    changeType.setProperty(QStringLiteral("ToMinimum"), int(common::ChangeType::ToMinimum));
    changeType.setProperty(QStringLiteral("ToMaximum"), int(common::ChangeType::ToMaximum));
    engine_.globalObject().setProperty(QStringLiteral("ChangeType"), changeType);

    auto checkState = engine_.newObject();
    checkState.setProperty(QStringLiteral("Unchecked"), int(Qt::Unchecked));
    checkState.setProperty(QStringLiteral("PartiallyChecked"), int(Qt::PartiallyChecked));
    checkState.setProperty(QStringLiteral("Checked"), int(Qt::Checked));
    engine_.globalObject().setProperty(QStringLiteral("CheckState"), checkState);

    auto appState = engine_.newObject();
    appState.setProperty(QStringLiteral("Running"), int(AppState::Running));
    appState.setProperty(QStringLiteral("Closed"), int(AppState::Closed));
    appState.setProperty(QStringLiteral("Failed"), int(AppState::Failed));
    engine_.globalObject().setProperty(QStringLiteral("AppState"), appState);

    auto platform = engine_.newObject();
    platform.setProperty(QStringLiteral("Linux"), int(core::Platform::Linux));
    platform.setProperty(QStringLiteral("MacOS"), int(core::Platform::MacOS));
    platform.setProperty(QStringLiteral("Windows"), int(core::Platform::Windows));
    platform.setProperty(QStringLiteral("Android"), int(core::Platform::Android));
    engine_.globalObject().setProperty(QStringLiteral("Platform"), platform);

    const char *prelude = R"(
        var launch = function(){ return __qtiva.launch.apply(__qtiva, arguments); };
        var use = function(){ return __qtiva.use.apply(__qtiva, arguments); };
        var close = function(){ return __qtiva.close.apply(__qtiva, arguments); };
        var appState = function(){ return __qtiva.appState.apply(__qtiva, arguments); };
        var appPlatform = function(){ return __qtiva.appPlatform.apply(__qtiva, arguments); };
        var waitForClose = function(){ return __qtiva.waitForClose.apply(__qtiva, arguments); };

        var waitFor = function(){ return __qtiva.waitFor.apply(__qtiva, arguments); };
        var waitForCreation = function(){ return __qtiva.waitForCreation.apply(__qtiva, arguments); };
        var buttonClick = function(){ return __qtiva.buttonClick.apply(__qtiva, arguments); };
        var buttonDblClick = function(){ return __qtiva.buttonDblClick.apply(__qtiva, arguments); };
        var buttonPress = function(){ return __qtiva.buttonPress.apply(__qtiva, arguments); };
        var checkButton = function(){ return __qtiva.checkButton.apply(__qtiva, arguments); };
        var mouseClick = function(){ return __qtiva.mouseClick.apply(__qtiva, arguments); };
        var mouseDblClick = function(){ return __qtiva.mouseDblClick.apply(__qtiva, arguments); };
        var mouseAreaClick = function(){ return __qtiva.mouseAreaClick.apply(__qtiva, arguments); };
        var mouseAreaDblClick = function(){ return __qtiva.mouseAreaDblClick.apply(__qtiva, arguments); };
        var mouseAreaPress = function(){ return __qtiva.mouseAreaPress.apply(__qtiva, arguments); };
        var touchClick = function(){ return __qtiva.touchClick.apply(__qtiva, arguments); };
        var buttonHold = function(){ return __qtiva.buttonHold.apply(__qtiva, arguments); };
        var mouseAreaHold = function(){ return __qtiva.mouseAreaHold.apply(__qtiva, arguments); };
        var mouseHold = function(){ return __qtiva.mouseHold.apply(__qtiva, arguments); };
        var touchHold = function(){ return __qtiva.touchHold.apply(__qtiva, arguments); };
        var clickOutside = function(){ return __qtiva.clickOutside.apply(__qtiva, arguments); };
        var findDelegate = function(){ return __qtiva.findDelegate.apply(__qtiva, arguments); };
        var findDelegates = function(){ return __qtiva.findDelegates.apply(__qtiva, arguments); };
        var touchDblClick = function(){ return __qtiva.touchDblClick.apply(__qtiva, arguments); };
        var setText = function(){ return __qtiva.setText.apply(__qtiva, arguments); };
        var typeText = function(){ return __qtiva.typeText.apply(__qtiva, arguments); };
        var keyEvent = function(){ return __qtiva.keyEvent.apply(__qtiva, arguments); };
        var setValue = function(){ return __qtiva.setValue.apply(__qtiva, arguments); };
        var changeValue = function(){ return __qtiva.changeValue.apply(__qtiva, arguments); };
        var getProperty = function(){ return __qtiva.getProperty.apply(__qtiva, arguments); };
        var getAppEnv = function(){ return __qtiva.getAppEnv.apply(__qtiva, arguments); };
        var verify = function(){ return __qtiva.verify.apply(__qtiva, arguments); };
        var closeDialog = function(){ return __qtiva.closeDialog.apply(__qtiva, arguments); };
        var closeWindow = function(){ return __qtiva.closeWindow.apply(__qtiva, arguments); };
        var wheelEvent = function(){ return __qtiva.wheelEvent.apply(__qtiva, arguments); };
        var selectItem = function(){ return __qtiva.selectItem.apply(__qtiva, arguments); };
        var selectTabItem = function(){ return __qtiva.selectTabItem.apply(__qtiva, arguments); };
        var selectViewItem = function(){ return __qtiva.selectViewItem.apply(__qtiva, arguments); };
        var delegateClick = function(){ return __qtiva.delegateClick.apply(__qtiva, arguments); };
        var delegateDblClick = function(){ return __qtiva.delegateDblClick.apply(__qtiva, arguments); };
        var expandDelegate = function(){ return __qtiva.expandDelegate.apply(__qtiva, arguments); };
        var collapseDelegate = function(){ return __qtiva.collapseDelegate.apply(__qtiva, arguments); };
        var triggerAction = function(){ return __qtiva.triggerAction.apply(__qtiva, arguments); };
        var undoCommand = function(){ return __qtiva.undoCommand.apply(__qtiva, arguments); };
        var setSelection = function(){ return __qtiva.setSelection.apply(__qtiva, arguments); };
        var clearSelection = function(){ return __qtiva.clearSelection.apply(__qtiva, arguments); };

        var sleep = function(){ return __qtiva.sleep.apply(__qtiva, arguments); };
        var setDefaultTimeout = function(){ return __qtiva.setDefaultTimeout.apply(__qtiva, arguments); };
        var getEnv = function(){ return __qtiva.getEnv.apply(__qtiva, arguments); };
        var setEnv = function(){ return __qtiva.setEnv.apply(__qtiva, arguments); };
        var unsetEnv = function(){ return __qtiva.unsetEnv.apply(__qtiva, arguments); };
        var assert = function(){ return __qtiva.assertCondition.apply(__qtiva, arguments); };
    )";
    engine_.evaluate(QString::fromLatin1(prelude), QStringLiteral("qtiva-prelude"));
}

void ScriptRunner::handleStep(const StepReport &step) noexcept
{
    report_.totalSteps++;
    if (!step.success) {
        Q_ASSERT(step.error.has_value());
        report_.failedStep = step;
        handleError(step.error.has_value()
                        ? *(step.error)
                        : QCoreApplication::translate("ScriptRunner", "Unknown error"));
    }
    else {
        report_.passedSteps++;
        if (showElapsed_) {
            utils::log::stepElapsed(true, step.apiName, step.mappingId.value_or(QString()),
                                    step.appId.value_or(QString()), step.elapsedMs);
        }
    }
}

void ScriptRunner::handleError(const QString &error) noexcept
{
    Q_ASSERT(!error.isEmpty());
    engine_.throwError(error);
}

JsOptError ScriptRunner::finalizeActiveHandles() noexcept
{
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    // Between commands the daemon handles no events: let it see a crash that has already happened,
    // closeAll() would take it for a normal exit
    QCoreApplication::processEvents();

    JsOptError error;
    bool done = !appManager_.hasActiveInstances();

    if (!done) {
        // The last action of the script, or the state it failed in, stays in sight
        pauseForObserver();
        done = !appManager_.hasActiveInstances();
    }
    if (!done) {
        QObject::connect(&appManager_, &app::AppManager::allAppsClosed, &loop, [&]() {
            if (done) {
                return;
            }
            done = true;
            if (loop.isRunning()) {
                loop.quit();
            }
        });
        QObject::connect(&timer, &QTimer::timeout, &loop, [&]() {
            if (done) {
                return;
            }
            if (loop.isRunning()) {
                loop.quit();
            }
        });
        timer.start(defaultTimeoutMs_);
        appManager_.closeAll();
        loop.exec();
        if (!done) {
            appManager_.forceCloseAll();
            error = QCoreApplication::translate(
                "ScriptRunner", "Forced shutdown of remaining AUT instances after cleanup timeout");
        }
    }

    for (auto it = handles_.begin(); it != handles_.end(); ++it) {
        auto term = appManager_.terminalState(it->instanceId);
        if (!term.has_value()) {
            continue;
        }
        // The handle is still active: no command has told the script about the failure
        if (it->active && !term->closedSuccessfully) {
            error = QCoreApplication::translate("ScriptRunner",
                                                "Application '%1' terminated unsuccessfully: %2")
                        .arg(it->appId, term->error);
        }
        it->active = false;
    }

    if (currentHandle_ != 0 && handles_.contains(currentHandle_)
        && !handles_[currentHandle_].active) {
        currentHandle_ = 0;
    }

    return error;
}

JsOptError ScriptRunner::checkAUTIsAlive(quint64 handleId) noexcept
{
    auto &state = handles_[handleId];
    if (state.active && appManager_.instance(state.instanceId) != nullptr) {
        return std::nullopt;
    }

    const auto term = appManager_.terminalState(state.instanceId);
    state.active = false;
    if (currentHandle_ == handleId) {
        currentHandle_ = 0;
    }

    if (!term.has_value()) {
        return QCoreApplication::translate("ScriptRunner",
                                           "Seems like application was never launched");
    }
    if (term->closedSuccessfully) {
        return QCoreApplication::translate("ScriptRunner", "Application is already closed");
    }
    return term->error.isEmpty() ? QCoreApplication::translate(
                                       "ScriptRunner", "Application terminated unsuccessfully")
                                 : term->error;
}

JsOptError ScriptRunner::checkAUTIsSelected() noexcept
{
    if (currentHandle_ == 0) {
        return QCoreApplication::translate(
            "ScriptRunner", "No current AUT selected. Call use(AUT) before object actions.");
    }
    if (!handles_.contains(currentHandle_)) {
        return QCoreApplication::translate("ScriptRunner", "Current app handle is invalid");
    }
    return std::nullopt;
}

std::pair<quint64, JsOptError>
ScriptRunner::launchImpl(const QString &appId, const QString &profileKey, int timeoutMs) noexcept
{
    const auto instanceId = QStringLiteral("%1__%2").arg(appId).arg(nextHandle_);

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    bool loopFinished = false;
    bool launched = false;
    core::Platform platform{};
    JsOptError error;

    const auto finishErr = [&](const QString &id, const QString &e) {
        if (loopFinished || id != instanceId) {
            return;
        }
        loopFinished = true;
        error = e;
        if (loop.isRunning()) {
            loop.quit();
        }
    };
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
        if (loopFinished) {
            return;
        }
        loopFinished = true;
        error
            = QCoreApplication::translate("ScriptRunner", "Launch timeout (%1 ms)").arg(timeoutMs);
        if (loop.isRunning()) {
            loop.quit();
        }
    });
    QObject::connect(&appManager_, &app::AppManager::appAgentConnected, &loop,
                     [&](const QString &id) {
                         if (loopFinished || id != instanceId) {
                             return;
                         }
                         loopFinished = true;
                         launched = true;
                         platform = appManager_.instance(id)->platform();
                         if (loop.isRunning()) {
                             loop.quit();
                         }
                     });
    QObject::connect(&appManager_, &app::AppManager::appLaunchFailed, &loop, finishErr);
    QObject::connect(&appManager_, &app::AppManager::appCriticalError, &loop, finishErr);

    timer.start(timeoutMs);
    appManager_.launchApp(appId, profileKey, instanceId);

    if (!loopFinished) {
        loop.exec();
    }

    if (!launched) {
        return { 0, error };
    }

    // TODO: read mappings before launch (when separate function
    // for appId+profileKey check will be implemented)
    if (!mappings_.contains(appId)) {
        QHash<QString, QString> byId;
        const auto len = session_.mappingLenFor(appId);
        for (size_t i = 0; i < len; ++i) {
            auto [id, path] = session_.mappingDataAtFor(appId, i);
            byId.insert(std::move(id), std::move(path));
        }
        mappings_.insert(appId, byId);
    }

    const quint64 handle = nextHandle_++;
    handles_.insert(handle, HandleState{ instanceId, appId, profileKey, platform, true });
    Q_ASSERT(!error.has_value());
    return { handle, std::nullopt };
}

JsOptError ScriptRunner::closeImpl(quint64 handleId) noexcept
{
    if (!handles_.contains(handleId)) {
        return QCoreApplication::translate("ScriptRunner", "Invalid app handle");
    }

    auto &state = handles_[handleId];
    bool timeoutError = false;

    auto finishFromTerminal = [&]() -> JsOptError {
        const auto term = appManager_.terminalState(state.instanceId);
        Q_ASSERT(term.has_value());
        if (!term.has_value()) {
            return QCoreApplication::translate("ScriptRunner",
                                               "Seems like application was never launched");
        }
        state.active = false;
        if (currentHandle_ == handleId) {
            currentHandle_ = 0;
        }
        if (term->closedSuccessfully) {
            return std::nullopt;
        }
        if (timeoutError) {
            return QCoreApplication::translate("ScriptRunner", "Close timeout (%1 ms)")
                .arg(defaultTimeoutMs_);
        }
        return term->error.isEmpty() ? QCoreApplication::translate(
                                           "ScriptRunner", "Application terminated unsuccessfully")
                                     : term->error;
    };

    // A crash that has already happened must not pass for a normal exit
    QCoreApplication::processEvents();
    if (!state.active || appManager_.instance(state.instanceId) == nullptr) {
        return finishFromTerminal();
    }
    // The last action before close() stays in sight
    pauseForObserver();
    if (appManager_.instance(state.instanceId) == nullptr) {
        return finishFromTerminal();
    }

    bool loopFinished = false;
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    auto finished = [&](std::optional<QString> id) {
        if (loopFinished || (id.has_value() && *id != state.instanceId)) {
            return;
        }
        if (!id.has_value()) {
            timeoutError = true;
        }
        loopFinished = true;
        if (loop.isRunning()) {
            loop.quit();
        }
    };
    QObject::connect(&timer, &QTimer::timeout, &loop, [&finished] { finished(std::nullopt); });
    QObject::connect(&appManager_, &app::AppManager::appClosed, &loop,
                     [&finished](const QString &id) { finished(id); });
    QObject::connect(&appManager_, &app::AppManager::appCriticalError, &loop,
                     [&finished](const QString &id, const QString &) { finished(id); });

    timer.start(defaultTimeoutMs_);
    appManager_.closeApp(state.instanceId);

    if (!loopFinished && appManager_.instance(state.instanceId) == nullptr) {
        return finishFromTerminal();
    }
    if (!loopFinished) {
        loop.exec();
    }
    return finishFromTerminal();
}

JsOptError ScriptRunner::useImpl(quint64 handleId) noexcept
{
    if (!handles_.contains(handleId)) {
        return QCoreApplication::translate("ScriptRunner", "Invalid app handle");
    }

    if (auto autIsDead = checkAUTIsAlive(handleId)) {
        return autIsDead;
    }

    currentHandle_ = handleId;
    return std::nullopt;
}

JsOptError ScriptRunner::waitForCloseImpl(quint64 handleId, int timeoutMs) noexcept
{
    if (!handles_.contains(handleId)) {
        return QCoreApplication::translate("ScriptRunner", "Invalid app handle");
    }

    auto &state = handles_[handleId];
    if (appStateOf(state.instanceId) == AppState::Running) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        const auto ended = [&loop, &state](const QString &id) {
            if (id == state.instanceId) {
                loop.quit();
            }
        };
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        QObject::connect(&appManager_, &app::AppManager::appClosed, &loop, ended);
        QObject::connect(&appManager_, &app::AppManager::appCriticalError, &loop,
                         [&ended](const QString &id, const QString &) { ended(id); });
        timer.start(timeoutMs);
        loop.exec();
    }

    const auto appState = appStateOf(state.instanceId);
    if (appState == AppState::Running) {
        return QCoreApplication::translate("ScriptRunner",
                                           "Application is still running after %1 ms")
            .arg(timeoutMs);
    }
    const auto term = appManager_.terminalState(state.instanceId);
    // The daemon closes the other apps when one fails. A handle that is still active was not
    // closed by the script
    const auto closedByFailure
        = state.active && term->closeRequested && appManager_.isShuttingDown();
    state.active = false;
    if (currentHandle_ == handleId) {
        currentHandle_ = 0;
    }
    if (appState == AppState::Closed) {
        if (closedByFailure) {
            return QCoreApplication::translate(
                "ScriptRunner", "Application was closed because another application failed");
        }
        return std::nullopt;
    }
    return term->error.isEmpty() ? QCoreApplication::translate(
                                       "ScriptRunner", "Application terminated unsuccessfully")
                                 : term->error;
}

ScriptRunner::AppState ScriptRunner::appStateOf(const QString &instanceId) const noexcept
{
    // The terminal state comes first: after a critical error the instance may still be
    // shutting down
    const auto term = appManager_.terminalState(instanceId);
    if (!term.has_value()) {
        Q_ASSERT_X(appManager_.instance(instanceId) != nullptr, "ScriptRunner::appStateOf",
                   "a launched app is gone without a terminal state");
        return AppState::Running;
    }
    return term->closedSuccessfully ? AppState::Closed : AppState::Failed;
}

ScriptRunner::ResolveRes ScriptRunner::resolveCurrentTarget(const QString &mappingId) noexcept
{
    if (mappingId.isEmpty()) {
        return { {}, QCoreApplication::translate("ScriptRunner", "Mapping id must not be empty") };
    }

    if (auto autIsNotSelected = checkAUTIsSelected()) {
        return { {}, autIsNotSelected };
    }

    auto &state = handles_[currentHandle_];
    if (auto autIsDead = checkAUTIsAlive(currentHandle_)) {
        return { {}, autIsDead };
    }

    const auto appMappingIt = mappings_.constFind(state.appId);
    Q_ASSERT(appMappingIt != mappings_.cend());
    if (appMappingIt == mappings_.cend()) {
        return { {},
                 QCoreApplication::translate("ScriptRunner", "No mapping loaded for app '%1'")
                     .arg(state.appId) };
    }

    const auto pathIt = appMappingIt->constFind(mappingId);
    if (pathIt == appMappingIt->cend()) {
        return { {},
                 QCoreApplication::translate("ScriptRunner", "Unknown mapping id '%1' for app '%2'")
                     .arg(mappingId, state.appId) };
    }

    return { ResolvedTarget{ currentHandle_, state.instanceId, state.appId, mappingId, *pathIt,
                             QJsonObject(), QString() },
             std::nullopt };
}

ScriptRunner::ResolveRes ScriptRunner::resolveExplicitTarget(quint64 handleId,
                                                             const QString &targetPath,
                                                             std::optional<QString> mappingId,
                                                             QJsonObject delegateQuery,
                                                             QString delegateKey) noexcept
{
    if (handleId == 0 || !handles_.contains(handleId)) {
        return { {}, QCoreApplication::translate("ScriptRunner", "Invalid target reference") };
    }
    if (targetPath.isEmpty()) {
        return { {},
                 QCoreApplication::translate("ScriptRunner", "Target reference has empty path") };
    }

    auto &state = handles_[handleId];
    if (auto autIsDead = checkAUTIsAlive(handleId)) {
        return { {}, autIsDead };
    }

    return { ResolvedTarget{ handleId, state.instanceId, state.appId, mappingId.value_or(QString()),
                             targetPath, std::move(delegateQuery), std::move(delegateKey) },
             std::nullopt };
}

ScriptRunner::ResolveRes ScriptRunner::resolveCurrentApp() noexcept
{
    if (auto autIsNotSelected = checkAUTIsSelected()) {
        return { {}, autIsNotSelected };
    }
    return resolveApp(currentHandle_);
}

ScriptRunner::ResolveRes ScriptRunner::resolveApp(quint64 handleId) noexcept
{
    if (!handles_.contains(handleId)) {
        return { {}, QCoreApplication::translate("ScriptRunner", "Invalid app handle") };
    }
    auto &state = handles_[handleId];
    if (auto autIsDead = checkAUTIsAlive(handleId)) {
        return { {}, autIsDead };
    }
    return { ResolvedTarget{ handleId, state.instanceId, state.appId, QString(), QString(),
                             QJsonObject(), QString() },
             std::nullopt };
}

ScriptRunner::ReplayRes ScriptRunner::sendPlaybackRequest(const ResolvedTarget &target,
                                                          ipc::playback::Command command,
                                                          QJsonObject params,
                                                          int timeoutMs) noexcept
{
    if (timeoutMs < 1) {
        timeoutMs = defaultTimeoutMs_;
    }

    const auto requestId = QString::number(requestSeq_++);
    QJsonObject request;
    request.insert(QLatin1String(ipc::key::kType),
                   QLatin1String(ipc::playback::msg::kPlaybackRequest));
    request.insert(QLatin1String(ipc::playback::key::kRequestId), requestId);
    request.insert(QLatin1String(ipc::playback::key::kCommandType),
                   ipc::playback::commandToWire(command));
    request.insert(QLatin1String(ipc::key::kTargetPath), target.targetPath);
    if (!target.delegateKey.isEmpty()) {
        request.insert(QLatin1String(ipc::playback::key::kDelegateKey), target.delegateKey);
    }
    else if (!target.delegateQuery.isEmpty()) {
        request.insert(QLatin1String(ipc::playback::key::kDelegateQuery), target.delegateQuery);
    }
    request.insert(QLatin1String(ipc::playback::key::kTimeoutMs), timeoutMs);
    for (auto it = params.begin(), end = params.end(); it != end; ++it) {
        request.insert(it.key(), it.value());
    }

    const auto commandToken = QString::fromLatin1(ipc::playback::commandName(command));

    if (auto autIsDead = checkAUTIsAlive(target.handleId)) {
        return { {}, autIsDead };
    }

    if (!appManager_.sendMessage(target.instanceId, request)) {
        return { {},
                 QCoreApplication::translate("ScriptRunner",
                                             "Failed to send playback request to AUT '%1'")
                     .arg(target.appId) };
    }

    PlaybackReply reply;
    JsOptError waitError;
    bool done = false;

    QEventLoop loop;
    QTimer guardTimer;
    guardTimer.setSingleShot(true);

    // Grace state for clean AUT exit during a pending request - see the
    // appClosed lambda and the grace timer's timeout lambda below
    bool appClosedSeen = false;
    QTimer appClosedGraceTimer;
    appClosedGraceTimer.setSingleShot(true);

    QObject::connect(
        &appManager_, &app::AppManager::appAgentMessage, &loop,
        [&](const QString &instanceId, const QJsonObject &msg) {
            if (done || instanceId != target.instanceId) {
                return;
            }

            const auto type = msg.value(QLatin1String(ipc::key::kType)).toString();
            if (type != QLatin1String(ipc::playback::msg::kPlaybackResult)) {
                return;
            }
            if (msg.value(QLatin1String(ipc::playback::key::kRequestId)).toString() != requestId) {
                return;
            }

            done = true;
            reply.ok = msg.value(QLatin1String(ipc::playback::key::kOk)).toBool(false);
            reply.errorCode = ipc::playback::wireToError(
                msg.value(QLatin1String(ipc::playback::key::kErrorCode)).toInt(0));
            reply.errorObjectClass
                = msg.value(QLatin1String(ipc::playback::key::kErrorObjectClass)).toString();
            reply.errorMissingProperty
                = msg.value(QLatin1String(ipc::playback::key::kErrorMissingProperty)).toString();
            reply.errorDiagnostic
                = msg.value(QLatin1String(ipc::playback::key::kErrorDiagnostic)).toString();
            reply.errorActual = msg.value(QLatin1String(ipc::playback::key::kErrorActual));
            reply.errorActualType
                = msg.value(QLatin1String(ipc::playback::key::kErrorActualType)).toString();
            reply.errorExpected = msg.value(QLatin1String(ipc::playback::key::kErrorExpected));
            reply.elapsedMs = msg.value(QLatin1String(ipc::playback::key::kElapsedMs)).toInt(0);
            reply.result = msg.value(QLatin1String(ipc::playback::key::kResult));

            if (loop.isRunning()) {
                loop.quit();
            }
        });

    QObject::connect(&appManager_, &app::AppManager::appCriticalError, &loop,
                     [&](const QString &instanceId, const QString &error) {
                         if (done || instanceId != target.instanceId) {
                             return;
                         }

                         done = true;
                         handles_[target.handleId].active = false;
                         waitError = error.isEmpty() ? QCoreApplication::translate(
                                                           "ScriptRunner",
                                                           "AUT '%1' failed while '%2' was pending")
                                                           .arg(target.appId, commandToken)
                                                     : error;
                         if (loop.isRunning()) {
                             loop.quit();
                         }
                     });

    QObject::connect(&appManager_, &app::AppManager::appClosed, &loop,
                     [&](const QString &instanceId) {
                         if (done || instanceId != target.instanceId) {
                             return;
                         }
                         // Clean exit during a pending request is ambiguous: it may be the intended
                         // side-effect of the command (Exit/Quit-style buttons, closeWindow on last
                         // window) or an unrelated shutdown. Don't fail immediately - start a grace
                         // window so a reply already in flight can still land. AppInstance has
                         // already filtered out crashes (those go through appCriticalError), so
                         // reaching here means exit code 0.
                         appClosedSeen = true;
                         appClosedGraceTimer.start(kAppClosedGraceMs);
                     });

    QObject::connect(&appClosedGraceTimer, &QTimer::timeout, &loop, [&] {
        if (done || !appClosedSeen) {
            return;
        }
        done = true;
        // No reply arrived during the grace window. Synthesise success - the command's most
        // plausible outcome is that it triggered the clean exit we just observed. A reply with
        // ok=false would have pre-empted us via appAgentMessage; absence of any reply combined with
        // a clean exit is, by elimination, success. A command that only waits or reads cannot
        // trigger an exit: ActionRunner turns appClosed into an error for it.
        reply.ok = true;
        reply.appClosed = true;
        if (loop.isRunning()) {
            loop.quit();
        }
    });

    QObject::connect(&guardTimer, &QTimer::timeout, &loop, [&] {
        if (done) {
            return;
        }
        done = true;
        waitError = QCoreApplication::translate(
                        "ScriptRunner", "Timed out while waiting for playback reply for '%1'")
                        .arg(commandToken);
        if (loop.isRunning()) {
            loop.quit();
        }
    });

    // The agent spends up to timeoutMs waiting for the target to be ready and
    // then gives the action itself up to timeoutMs once more
    guardTimer.start(static_cast<int>(qMin<qint64>(
        2 * static_cast<qint64>(timeoutMs) + kIPCHandleAddonMs, std::numeric_limits<int>::max())));
    loop.exec();

    if (waitError.has_value()) {
        return { {}, waitError };
    }

    if (!reply.ok) {
        ErrorFormatContext ctx;
        ctx.appId = target.appId;
        ctx.mappingId = target.mappingId;
        ctx.targetPath = target.targetPath;
        ctx.delegateQuery = target.delegateQuery;
        ctx.timeoutMs = timeoutMs;
        ctx.command = command;
        ErrorDetails details;
        details.objectClass = reply.errorObjectClass;
        details.missingProperty = reply.errorMissingProperty;
        details.diagnostic = reply.errorDiagnostic;
        details.actualValue = reply.errorActual;
        details.actualType = reply.errorActualType;
        details.expectedValue = reply.errorExpected;
        return { reply, formatPlaybackError(reply.errorCode, ctx, details) };
    }

    return { reply, std::nullopt };
}
} // namespace qtiva::playback
