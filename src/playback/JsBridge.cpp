#include "JsBridge.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>

namespace {
inline constexpr char kAppHandleMark[] = "__qtivaAppHandle";
inline constexpr char kErrorApiUsage[] = "Incorrect API usage";

std::pair<quint64, std::optional<QString>> unwrapAppHandleId(const QJSValue &handle) noexcept
{
    bool isIdOk = false;
    const auto idRaw = handle.property(QLatin1String(kAppHandleMark)).toString();
    const auto id = idRaw.toULongLong(&isIdOk);
    Q_ASSERT(isIdOk);

    if (!isIdOk) {
        return { 0, QCoreApplication::translate("JsBridge", "Invalid application handle") };
    }
    return { id, std::nullopt };
}

std::pair<int, std::optional<QString>> unwrapTimeout(const QJSValue &raw) noexcept
{
    Q_ASSERT(raw.isNumber());
    const auto rawTimeout = raw.toNumber();
    if (rawTimeout < 1) {
        return { -1, QCoreApplication::translate("JsBridge", "Timeout value must be >= 1 second") };
    }
    // TODO: check if timeout <= int::max()
    return { static_cast<int>(rawTimeout * 1000), std::nullopt };
}

bool argPassed(const QJSValue &arg) noexcept
{
    return !arg.isUndefined() && !arg.isNull();
}
} // namespace

namespace qtiva::playback {
QJSValue JsBridge::launch(const QString &appId, const QJSValue &arg2, const QJSValue &arg3) noexcept
{
    QElapsedTimer timer;
    timer.start();

    QString profileKey;
    auto timeoutMs = runner_.defaultTimeoutMs_;
    std::optional<QString> error;

    if (arg2.isString()) {
        profileKey = arg2.toString();
        if (arg3.isNumber()) {
            auto unwrapRes = unwrapTimeout(arg3);
            timeoutMs = unwrapRes.first;
            error = std::move(unwrapRes.second);
        }
        else if (argPassed(arg3)) {
            error = QLatin1String(kErrorApiUsage);
        }
    }
    else if (arg2.isNumber()) {
        auto unwrapRes = unwrapTimeout(arg3);
        timeoutMs = unwrapRes.first;
        error = std::move(unwrapRes.second);

        if (!error.has_value() && argPassed(arg3)) {
            error = QLatin1String(kErrorApiUsage);
        }
    }
    else if (argPassed(arg2) || argPassed(arg3)) {
        error = QLatin1String(kErrorApiUsage);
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
    step.error = error;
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

    auto [id, error] = unwrapAppHandleId(handle);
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
    step.error = error;
    runner_.handleStep(step);
}

void JsBridge::close(const QJSValue &handle) noexcept
{
    QElapsedTimer timer;
    timer.start();

    auto [id, error] = unwrapAppHandleId(handle);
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
    step.error = error;
    runner_.handleStep(step);
}
} // namespace qtiva::playback
