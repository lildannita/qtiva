#include "JsBridge.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>

#include "ActionRunner.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace qtiva::playback {

// ============================================================================
// Applications API
// ============================================================================

QJSValue JsBridge::launch(const QString &appId, const QJSValue &arg2, const QJSValue &arg3) noexcept
{
    QElapsedTimer timer;
    timer.start();

    QString profileKey;
    auto timeoutMs = runner_.defaultTimeoutMs_;
    JsOptError error;
    bool errorUsage = false;

    if (arg2.isString()) {
        profileKey = arg2.toString();
        if (arg3.isNumber()) {
            auto unwrapRes = unwrapJsTimeout(arg3);
            timeoutMs = unwrapRes.first;
            error = std::move(unwrapRes.second);
        }
        else if (argPassed(arg3)) {
            errorUsage = true;
        }
    }
    else if (arg2.isNumber()) {
        auto unwrapRes = unwrapJsTimeout(arg2);
        timeoutMs = unwrapRes.first;
        error = std::move(unwrapRes.second);

        if (argPassed(arg3)) {
            errorUsage = true;
        }
    }
    else if (argPassed(arg2) || argPassed(arg3)) {
        errorUsage = true;
    }

    if (errorUsage && !error.has_value()) {
        error = getApiUsageError();
    }

    quint64 handle = 0;
    if (!error.has_value()) {
        auto launchRes = runner_.launchImpl(appId, profileKey, timeoutMs);
        handle = launchRes.first;
        error = std::move(launchRes.second);
    }
    const auto elapsed = timer.elapsed();
    const auto isError = handle == 0;
    Q_ASSERT(!isError || error.has_value());

    ScriptRunner::StepReport step;
    step.success = !isError;
    step.elapsedMs = elapsed;
    step.apiName = QStringLiteral("launch");
    step.appId = appId;
    step.error = std::move(error);
    runner_.handleStep(step);

    if (isError) {
        return QJSValue(QJSValue::UndefinedValue);
    }

    auto obj = runner_.engine_.newObject();
    obj.setProperty(QLatin1String(kAppHandleMark), QString::number(handle));
    return obj;
}

void JsBridge::use(const QJSValue &handle) noexcept
{
    QElapsedTimer timer;
    timer.start();

    auto [id, error] = unwrapHandleId(handle, true);
    if (!error.has_value()) {
        Q_ASSERT(id != 0);
        error = runner_.useImpl(id);
    }

    const auto elapsed = timer.elapsed();
    const auto isError = error.has_value();

    ScriptRunner::StepReport step;
    step.success = !isError;
    step.elapsedMs = elapsed;
    step.apiName = QStringLiteral("use");
    if (!isError) {
        const auto state = runner_.handles_.value(id);
        step.appId = state.appId;
    }
    step.error = std::move(error);
    runner_.handleStep(step);
}

void JsBridge::close(const QJSValue &handle) noexcept
{
    QElapsedTimer timer;
    timer.start();

    auto [id, error] = unwrapHandleId(handle, true);
    if (!error.has_value()) {
        Q_ASSERT(id != 0);
        error = runner_.closeImpl(id);
    }

    const auto elapsed = timer.elapsed();
    const auto isError = error.has_value();

    ScriptRunner::StepReport step;
    step.success = !isError;
    step.elapsedMs = elapsed;
    step.apiName = QStringLiteral("close");
    if (!isError) {
        const auto state = runner_.handles_.value(id);
        step.appId = state.appId;
    }
    step.error = std::move(error);
    runner_.handleStep(step);
}

// ============================================================================
// Test API
// ============================================================================

QJSValue JsBridge::waitFor(const QJSValue &target, const QJSValue &timeout) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::WaitFor,
        TargetSource::MappingOnly,
        TimeoutPolicy::Accepted,
        ResultShape::TargetRef,
    };
    return ActionRunner::run(runner_, spec, target, {}, timeout, {}, {});
}

QJSValue JsBridge::waitForCreation(const QJSValue &target, const QJSValue &timeout) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::WaitForCreation,
        TargetSource::MappingOnly,
        TimeoutPolicy::Accepted,
        ResultShape::TargetRef,
    };
    return ActionRunner::run(runner_, spec, target, {}, timeout, {}, {});
}

void JsBridge::buttonClick(const QJSValue &target) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ButtonClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    ActionRunner::run(runner_, spec, target, {}, QJSValue(), {}, {});
}

// ============================================================================
// Tools API
// ============================================================================

void JsBridge::sleep(double sec) noexcept
{
    auto [timeout, error] = unwrapTimeout(sec);
    if (error.has_value()) {
        runner_.handleError(*error);
        return;
    }

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeout);
    loop.exec();
}

void JsBridge::setDefaultTimeout(double sec) noexcept
{
    auto [timeout, error] = unwrapTimeout(sec);
    if (error.has_value()) {
        runner_.handleError(*error);
    }
    else {
        runner_.defaultTimeoutMs_ = timeout;
    }
}
} // namespace qtiva::playback
