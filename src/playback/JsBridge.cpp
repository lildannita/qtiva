#include "JsBridge.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonObject>
#include <QTimer>

#include "common/ipc_playback_protocol.hpp"

namespace {
inline constexpr char kAppHandleMark[] = "__qtivaAppHandle";
inline constexpr char kTargetRefMark[] = "__qtivaTargetRef";
inline constexpr char kTargetHandleMark[] = "__qtivaTargetHandle";
inline constexpr char kTargetPathMark[] = "__qtivaTargetPath";
inline constexpr char kTargetMappingIdMark[] = "__qtivaTargetMappingId";

std::pair<quint64, JsOptError> unwrapHandleId(const QJSValue &handle,
                                              bool isAppHandle = false) noexcept
{
    bool isIdOk = false;
    const auto idRaw = handle
                           .property(isAppHandle ? QLatin1String(kAppHandleMark)
                                                 : QLatin1String(kTargetHandleMark))
                           .toString();
    const auto id = idRaw.toULongLong(&isIdOk);
    Q_ASSERT(isIdOk || idRaw.isEmpty());

    if (!isIdOk) {
        if (isAppHandle) {
            return { 0, QCoreApplication::translate("JsBridge", "Invalid application handle") };
        }
        else {
            return { 0, QCoreApplication::translate("JsBridge", "Invalid target handle") };
        }
    }
    return { id, std::nullopt };
}

std::pair<int, JsOptError> unwrapTimeout(double timeout) noexcept
{
    if (timeout < 1e-3) {
        return { -1, QCoreApplication::translate("JsBridge",
                                                 "Timeout value must be >= 1 millisecond") };
    }
    // TODO: check if timeout <= int::max()
    return { static_cast<int>(timeout * 1000.0), std::nullopt };
}

std::pair<int, JsOptError> unwrapJsTimeout(const QJSValue &raw) noexcept
{
    Q_ASSERT(raw.isNumber());
    const auto rawTimeout = raw.toNumber();
    return unwrapTimeout(rawTimeout);
}

std::pair<QString, JsOptError> unwrapMappingId(const QJSValue &target) noexcept
{
    if (target.isString()) {
        const auto mappingId = target.toString();
        if (!mappingId.isEmpty()) {
            return { mappingId, std::nullopt };
        }
    }
    return { {},
             QCoreApplication::translate("JsBridge", "Expected a non-empty mapping id string") };
}

QString getApiUsageError() noexcept
{
    return QCoreApplication::translate("JsBridge", "Incorrect API usage");
}

bool argPassed(const QJSValue &arg) noexcept
{
    return !arg.isUndefined() && !arg.isNull();
}
} // namespace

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
    QElapsedTimer timer;
    timer.start();

    JsOptError error;
    auto timeoutMs = runner_.defaultTimeoutMs_;
    if (argPassed(timeout)) {
        if (!timeout.isNumber()) {
            error = getApiUsageError();
        }
        else {
            auto unwrapRes = unwrapJsTimeout(timeout);
            timeoutMs = unwrapRes.first;
            error = std::move(unwrapRes.second);
        }
    }

    ScriptRunner::ResolvedTarget resolvedTarget;
    if (!error.has_value()) {
        auto [mapping, mappingError] = unwrapMappingId(target);
        if (mappingError.has_value()) {
            error = std::move(mappingError);
        }
        else {
            auto resolveRes = runner_.resolveCurrentTarget(mapping);
            resolvedTarget = std::move(resolveRes.first);
            error = std::move(resolveRes.second);
        }
    }

    QJSValue result(QJSValue::UndefinedValue);
    if (!error.has_value()) {
        auto requestRes = runner_.sendPlaybackRequest(
            resolvedTarget, ipc::playback::Command::WaitFor, QJsonObject(), timeoutMs);
        error = std::move(requestRes.second);
        if (!error.has_value()) {
            auto obj = runner_.engine_.newObject();
            obj.setProperty(QLatin1String(kTargetRefMark), true);
            obj.setProperty(QLatin1String(kTargetHandleMark),
                            QString::number(resolvedTarget.handleId));
            obj.setProperty(QLatin1String(kTargetPathMark), resolvedTarget.targetPath);
            if (!resolvedTarget.mappingId.isEmpty()) {
                obj.setProperty(QLatin1String(kTargetMappingIdMark), resolvedTarget.mappingId);
            }
            result = obj;
        }
    }

    ScriptRunner::StepReport step;
    step.success = !error.has_value();
    step.elapsedMs = timer.elapsed();
    step.apiName = QStringLiteral("waitFor");
    if (!resolvedTarget.appId.isEmpty()) {
        step.appId = resolvedTarget.appId;
    }
    if (!resolvedTarget.mappingId.isEmpty()) {
        step.mappingId = resolvedTarget.mappingId;
    }
    step.error = std::move(error);
    runner_.handleStep(step);

    return result;
}

QJSValue JsBridge::waitForCreation(const QJSValue &target, const QJSValue &timeout) noexcept
{
    // Mirrors waitFor, but issues the wait_for_creation command: the
    // daemon simply asks the agent to confirm the object exists in its
    // tracked model, without any visibility/enabled checks. Useful for
    // objects that don't have the standard visible/enabled properties,
    // or when the test just needs to know "has it been constructed yet".
    QElapsedTimer timer;
    timer.start();

    JsOptError error;
    auto timeoutMs = runner_.defaultTimeoutMs_;
    if (argPassed(timeout)) {
        if (!timeout.isNumber()) {
            error = getApiUsageError();
        }
        else {
            auto unwrapRes = unwrapJsTimeout(timeout);
            timeoutMs = unwrapRes.first;
            error = std::move(unwrapRes.second);
        }
    }

    ScriptRunner::ResolvedTarget resolvedTarget;
    if (!error.has_value()) {
        auto [mapping, mappingError] = unwrapMappingId(target);
        if (mappingError.has_value()) {
            error = std::move(mappingError);
        }
        else {
            auto resolveRes = runner_.resolveCurrentTarget(mapping);
            resolvedTarget = std::move(resolveRes.first);
            error = std::move(resolveRes.second);
        }
    }

    QJSValue result(QJSValue::UndefinedValue);
    if (!error.has_value()) {
        auto requestRes = runner_.sendPlaybackRequest(
            resolvedTarget, ipc::playback::Command::WaitForCreation, QJsonObject(), timeoutMs);
        error = std::move(requestRes.second);
        if (!error.has_value()) {
            auto obj = runner_.engine_.newObject();
            obj.setProperty(QLatin1String(kTargetRefMark), true);
            obj.setProperty(QLatin1String(kTargetHandleMark),
                            QString::number(resolvedTarget.handleId));
            obj.setProperty(QLatin1String(kTargetPathMark), resolvedTarget.targetPath);
            if (!resolvedTarget.mappingId.isEmpty()) {
                obj.setProperty(QLatin1String(kTargetMappingIdMark), resolvedTarget.mappingId);
            }
            result = obj;
        }
    }

    ScriptRunner::StepReport step;
    step.success = !error.has_value();
    step.elapsedMs = timer.elapsed();
    step.apiName = QStringLiteral("waitForCreation");
    if (!resolvedTarget.appId.isEmpty()) {
        step.appId = resolvedTarget.appId;
    }
    if (!resolvedTarget.mappingId.isEmpty()) {
        step.mappingId = resolvedTarget.mappingId;
    }
    step.error = std::move(error);
    runner_.handleStep(step);

    return result;
}

void JsBridge::buttonClick(const QJSValue &target) noexcept
{
    QElapsedTimer timer;
    timer.start();

    ScriptRunner::ResolvedTarget resolvedTarget;
    JsOptError error;

    if (target.isObject() && target.property(QLatin1String(kTargetRefMark)).toBool()) {
        auto unwrapRes = unwrapHandleId(target);
        if (unwrapRes.second.has_value()) {
            error = std::move(unwrapRes.second);
        }
        else {
            Q_ASSERT(unwrapRes.first != 0);
            const auto targetPath = target.property(QLatin1String(kTargetPathMark)).toString();
            const auto mappingId = target.property(QLatin1String(kTargetMappingIdMark)).toString();
            auto resolveRes = runner_.resolveExplicitTarget(
                unwrapRes.first, targetPath,
                mappingId.isEmpty() ? std::nullopt : std::optional<QString>(mappingId));
            resolvedTarget = std::move(resolveRes.first);
            error = std::move(resolveRes.second);
        }
    }
    else {
        auto mappingRes = unwrapMappingId(target);
        if (mappingRes.second.has_value()) {
            error = std::move(mappingRes.second);
        }
        else {
            auto resolveRes = runner_.resolveCurrentTarget(mappingRes.first);
            resolvedTarget = std::move(resolveRes.first);
            error = std::move(resolveRes.second);
        }
    }

    if (!error.has_value()) {
        auto requestRes
            = runner_.sendPlaybackRequest(resolvedTarget, ipc::playback::Command::ButtonClick);
        error = std::move(requestRes.second);
    }

    ScriptRunner::StepReport step;
    step.success = !error.has_value();
    step.elapsedMs = timer.elapsed();
    step.apiName = QStringLiteral("buttonClick");
    if (!resolvedTarget.appId.isEmpty()) {
        step.appId = resolvedTarget.appId;
    }
    if (!resolvedTarget.mappingId.isEmpty()) {
        step.mappingId = resolvedTarget.mappingId;
    }
    step.error = std::move(error);
    runner_.handleStep(step);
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
