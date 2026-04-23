#include "ScriptRunner.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>

#include "JsBridge.hpp"
#include "change_type.hpp"

namespace qtiva::playback {
ScriptRunner::ScriptRunner(core::Session &session) noexcept
    : session_(session)
    , appManager_(session)
    , showElapsed_(session.showElapsed())
    , defaultTimeoutMs_(session_.defaultTimeoutMs())
{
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
    const auto result = engine_.evaluate(QString::fromUtf8(file.readAll()), path);
    report_.elapsedMs = timer.elapsed();
    if (result.isError()) {
        report_.success = false;
        report_.error = QStringLiteral("%1:%2: %3")
                            .arg(result.property(QStringLiteral("fileName")).toString())
                            .arg(result.property(QStringLiteral("lineNumber")).toInt())
                            .arg(result.toString());
        finalizeActiveHandles();
        return false;
    }

    auto closeResult = finalizeActiveHandles();
    if (closeResult.has_value()) {
        report_.success = false;
        report_.error = std::move(*closeResult);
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

    const char *prelude = R"(
        var launch = function(){ return __qtiva.launch.apply(__qtiva, arguments); };
        var use = function(){ return __qtiva.use.apply(__qtiva, arguments); };
        var close = function(){ return __qtiva.close.apply(__qtiva, arguments); };

        var sleep = function(){ return __qtiva.sleep.apply(__qtiva, arguments); };
        var setDefaultTimeout = function(){ return __qtiva.setDefaultTimeout.apply(__qtiva, arguments); };
    )";
    engine_.evaluate(QString::fromLatin1(prelude), QStringLiteral("qtiva-prelude"));
}

void ScriptRunner::handleStep(const StepReport &step) noexcept
{
    if (!step.success) {
        Q_ASSERT(step.error.has_value());
        handleError(step.error.has_value()
                        ? *(step.error)
                        : QCoreApplication::translate("ScriptRunner", "Unknown error"));
    }
    else {
        report_.passedSteps++;
        if (showElapsed_) {
            // !! TODO: beautify output
            qInfo() << "elapsed:" << step.apiName << "app" << step.appId << "mapping"
                    << step.mappingId << step.elapsedMs << "ms";
        }
    }
}

void ScriptRunner::handleError(const QString &error) noexcept
{
    Q_ASSERT(!error.isEmpty());
    engine_.throwError(error);
}

std::optional<QString> ScriptRunner::finalizeActiveHandles() noexcept
{
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    std::optional<QString> error;
    bool done = !appManager_.hasActiveInstances();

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
        if (term.has_value()) {
            it->active = false;
        }
    }

    if (currentHandle_ != 0 && handles_.contains(currentHandle_)
        && !handles_[currentHandle_].active) {
        currentHandle_ = 0;
    }

    return error;
}

std::pair<quint64, std::optional<QString>>
ScriptRunner::launchImpl(const QString &appId, const QString &profileKey, int timeoutMs) noexcept
{
    const auto instanceId = QStringLiteral("%1__%2").arg(appId).arg(nextHandle_);

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    bool loopFinished = false;
    bool launched = false;
    std::optional<QString> error;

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
    handles_.insert(handle, HandleState{ instanceId, appId, profileKey, true });
    Q_ASSERT(!error.has_value());
    return { handle, std::nullopt };
}

std::optional<QString> ScriptRunner::closeImpl(quint64 handleId) noexcept
{
    if (!handles_.contains(handleId)) {
        return QCoreApplication::translate("ScriptRunner", "Invalid app handle");
    }

    auto &state = handles_[handleId];
    bool timeoutError = false;

    auto finishFromTerminal = [&]() -> std::optional<QString> {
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

    if (!state.active || appManager_.instance(state.instanceId) == nullptr) {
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

std::optional<QString> ScriptRunner::useImpl(quint64 handleId) noexcept
{
    if (!handles_.contains(handleId)) {
        return QCoreApplication::translate("ScriptRunner", "Invalid app handle");
    }

    auto &state = handles_[handleId];
    auto failFromTerminal = [&]() -> std::optional<QString> {
        const auto term = appManager_.terminalState(state.instanceId);

        state.active = false;
        if (currentHandle_ == handleId) {
            currentHandle_ = 0;
        }

        Q_ASSERT(term.has_value());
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
    };

    if (!state.active || appManager_.instance(state.instanceId) == nullptr) {
        return failFromTerminal();
    }

    currentHandle_ = handleId;
    return std::nullopt;
}
} // namespace qtiva::playback