#include "ActionRunner.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLatin1String>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "common/change_type.hpp"

namespace qtiva::playback {
bool argPassed(const QJSValue &arg) noexcept
{
    return !arg.isUndefined() && !arg.isNull();
}

QString getApiUsageError() noexcept
{
    return QCoreApplication::translate("JsBridge", "Incorrect API usage");
}

std::pair<quint64, JsOptError> unwrapHandleId(const QJSValue &handle, bool isAppHandle) noexcept
{
    bool isIdOk = false;
    const auto mark = handle.property(isAppHandle ? QLatin1String(kAppHandleMark)
                                                  : QLatin1String(kTargetHandleMark));
    // A value without the mark reads as undefined, which toString() would turn into "undefined"
    const auto idRaw = mark.isString() ? mark.toString() : QString();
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
    // What undefined turns into. It passes any check with < or >
    if (std::isnan(timeout)) {
        return { -1, QCoreApplication::translate("JsBridge", "Timeout value must be a number") };
    }
    if (timeout < 1e-3) {
        return { -1, QCoreApplication::translate("JsBridge",
                                                 "Timeout value must be >= 1 millisecond") };
    }
    const auto timeoutMs = timeout * 1000.0;
    constexpr auto kMaxTimeoutMs = std::numeric_limits<int>::max();
    if (timeoutMs > kMaxTimeoutMs) {
        return { -1, QCoreApplication::translate("JsBridge", "Timeout value must be <= %1 seconds")
                         .arg(kMaxTimeoutMs / 1000) };
    }
    return { static_cast<int>(timeoutMs), std::nullopt };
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

std::pair<int, JsOptError> unwrapMouseButton(const QJSValue &raw) noexcept
{
    if (!argPassed(raw) || !raw.isNumber()) {
        return { 0, getApiUsageError() };
    }
    const auto value = raw.toInt();
    static constexpr std::array<int, 6> kAllowed = {
        Qt::NoButton,     Qt::LeftButton, Qt::RightButton,
        Qt::MiddleButton, Qt::BackButton, Qt::ForwardButton,
    };
    for (auto allowed : kAllowed) {
        if (value == allowed) {
            return { value, std::nullopt };
        }
    }
    return { 0, QCoreApplication::translate("JsBridge", "Invalid mouse button value") };
}

std::pair<int, JsOptError> unwrapModifiers(const QJSValue &raw) noexcept
{
    if (!argPassed(raw) || !raw.isString()) {
        return { 0, getApiUsageError() };
    }
    static const std::array<std::pair<QLatin1String, Qt::KeyboardModifier>, 4> kNames = { {
        { QLatin1String("Meta"), Qt::MetaModifier },
        { QLatin1String("Ctrl"), Qt::ControlModifier },
        { QLatin1String("Alt"), Qt::AltModifier },
        { QLatin1String("Shift"), Qt::ShiftModifier },
    } };
    const auto text = raw.toString();
    int value = Qt::NoModifier;
    for (const auto &part : text.split(QLatin1Char('+'))) {
        const auto name = part.trimmed();
        const auto it = std::find_if(kNames.cbegin(), kNames.cend(), [&name](const auto &entry) {
            return name.compare(entry.first, Qt::CaseInsensitive) == 0;
        });
        if (it == kNames.cend()) {
            return { 0, QCoreApplication::translate(
                            "JsBridge",
                            "Unknown modifier '%1' in '%2', expected Meta, Ctrl, Alt or Shift")
                            .arg(name, text) };
        }
        value |= it->second;
    }
    return { value, std::nullopt };
}

std::pair<QString, JsOptError> unwrapString(const QJSValue &raw, bool nonEmpty) noexcept
{
    if (!argPassed(raw) || !raw.isString()) {
        return { {}, getApiUsageError() };
    }
    auto value = raw.toString();
    if (nonEmpty && value.isEmpty()) {
        return { {}, getApiUsageError() };
    }
    return { value, std::nullopt };
}

std::pair<int, JsOptError> unwrapChangeType(const QJSValue &raw) noexcept
{
    if (!argPassed(raw) || !raw.isNumber()) {
        return { 0, getApiUsageError() };
    }
    const auto value = raw.toInt();
    static constexpr std::array<int, 10> kAllowed = {
        int(common::ChangeType::Up),
        int(common::ChangeType::DblUp),
        int(common::ChangeType::Down),
        int(common::ChangeType::DblDown),
        int(common::ChangeType::SingleStepAdd),
        int(common::ChangeType::SingleStepSub),
        int(common::ChangeType::PageStepAdd),
        int(common::ChangeType::PageStepSub),
        int(common::ChangeType::ToMinimum),
        int(common::ChangeType::ToMaximum),
    };
    for (auto allowed : kAllowed) {
        if (value == allowed) {
            return { value, std::nullopt };
        }
    }
    return { 0, QCoreApplication::translate("JsBridge", "Invalid change type value") };
}

// ---------------------------------------------------------------------------
// ActionRunner
// ---------------------------------------------------------------------------

namespace {
    // Commands that change the app, as opposed to waiting for it or reading it
    bool isAppAction(ipc::playback::Command command) noexcept
    {
        using ipc::playback::Command;
        switch (command) {
        case Command::WaitForCreation:
        case Command::WaitFor:
        case Command::GetProperty:
        case Command::GetAppEnv:
        case Command::AppLocale:
        case Command::AppTranslate:
        case Command::Verify:
        case Command::FindDelegate:
        case Command::FindDelegates:
            return false;
        case Command::ButtonClick:
        case Command::CheckButton:
        case Command::SetText:
        case Command::MouseClick:
        case Command::MouseDblClick:
        case Command::TouchClick:
        case Command::TouchDblClick:
        case Command::ButtonPress:
        case Command::ButtonDblClick:
        case Command::MouseAreaPress:
        case Command::MouseAreaClick:
        case Command::MouseAreaDblClick:
        case Command::KeyEvent:
        case Command::TriggerAction:
        case Command::SelectItem:
        case Command::SelectTabItem:
        case Command::SelectViewItem:
        case Command::SetValue:
        case Command::ChangeValue:
        case Command::WheelEvent:
        case Command::CloseWindow:
        case Command::CloseDialog:
        case Command::DelegateClick:
        case Command::DelegateDblClick:
        case Command::ExpandDelegate:
        case Command::CollapseDelegate:
        case Command::UndoCommand:
        case Command::SetSelection:
        case Command::ClearSelection:
        case Command::TypeText:
        case Command::ButtonHold:
        case Command::MouseAreaHold:
        case Command::MouseHold:
        case Command::TouchHold:
        case Command::ClickOutside:
            return true;
        case Command::Unknown:
            Q_ASSERT_X(false, "isAppAction", "a call spec with the Unknown command");
            return false;
        }
        Q_UNREACHABLE();
    }
} // namespace

QJSValue ActionRunner::run(ScriptRunner &runner, const CallSpec &spec, const QJSValue &target,
                           const QJSValueList &extraArgs, const QJSValue &timeoutArg,
                           const ParamsBuilder &buildParams, const ResultMapper &mapResult) noexcept
{
    // Spec invariant: Custom shape <=> mapper supplied. The mapper is only
    // consulted when resultShape == Custom; carrying one for None/TargetRef
    // would be dead weight, and missing one for Custom would crash on use.
    Q_ASSERT((spec.resultShape == ResultShape::Custom) == static_cast<bool>(mapResult));

    // A method whose spec says NotAccepted should never receive a defined
    // timeoutArg from its JsBridge stub - this catches a wiring mistake at
    // the call site rather than letting it slip past as a usage error.
    Q_ASSERT(spec.timeoutPolicy != TimeoutPolicy::NotAccepted || !argPassed(timeoutArg));

    // Before the step timer: the pause is not part of the step time
    if (isAppAction(spec.command)) {
        runner.pauseForObserver();
    }

    QElapsedTimer timer;
    timer.start();

    JsOptError error;
    auto timeoutMs = runner.defaultTimeoutMs_;

    // (1) Optional trailing timeout
    if (spec.timeoutPolicy == TimeoutPolicy::Accepted && argPassed(timeoutArg)) {
        if (!timeoutArg.isNumber()) {
            error = getApiUsageError();
        }
        else {
            auto unwrapRes = unwrapJsTimeout(timeoutArg);
            timeoutMs = unwrapRes.first;
            error = std::move(unwrapRes.second);
        }
    }

    // (2) Target resolution
    ScriptRunner::ResolvedTarget resolvedTarget;
    if (!error.has_value()) {
        if (spec.targetSource == TargetSource::Targetless) {
            auto resolveRes = runner.resolveCurrentApp();
            resolvedTarget = std::move(resolveRes.first);
            error = std::move(resolveRes.second);
        }
        else if (spec.targetSource == TargetSource::App) {
            auto unwrapRes = unwrapHandleId(target, /*isAppHandle=*/true);
            if (unwrapRes.second.has_value()) {
                error = std::move(unwrapRes.second);
            }
            else {
                auto resolveRes = runner.resolveApp(unwrapRes.first);
                resolvedTarget = std::move(resolveRes.first);
                error = std::move(resolveRes.second);
            }
        }
        else {
            const auto isChained = spec.targetSource == TargetSource::TargetRefOrMapping
                                   && target.isObject()
                                   && target.property(QLatin1String(kTargetRefMark)).toBool();
            if (isChained) {
                auto unwrapRes = unwrapHandleId(target);
                if (unwrapRes.second.has_value()) {
                    error = std::move(unwrapRes.second);
                }
                else {
                    Q_ASSERT(unwrapRes.first != 0);
                    const auto stringMark = [&target](const char *mark) {
                        const auto value = target.property(QLatin1String(mark));
                        // A mark the ref lacks reads as undefined, which toString()
                        // would turn into "undefined"
                        return value.isString() ? value.toString() : QString();
                    };
                    const auto targetPath = stringMark(kTargetPathMark);
                    const auto mappingId = stringMark(kTargetMappingIdMark);
                    const auto delegateQuery
                        = QJsonDocument::fromJson(stringMark(kTargetDelegateQueryMark).toUtf8())
                              .object();
                    const auto delegateKey = stringMark(kTargetDelegateKeyMark);
                    auto resolveRes = runner.resolveExplicitTarget(
                        unwrapRes.first, targetPath,
                        mappingId.isEmpty() ? std::nullopt : std::optional<QString>(mappingId),
                        delegateQuery, delegateKey);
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
                    auto resolveRes = runner.resolveCurrentTarget(mappingRes.first);
                    resolvedTarget = std::move(resolveRes.first);
                    error = std::move(resolveRes.second);
                }
            }
        }
    }

    // (3) Command-specific params
    QJsonObject params;
    if (!error.has_value() && buildParams) {
        error = buildParams(extraArgs, params);
    }
    const auto queryKey = QLatin1String(ipc::playback::key::kDelegateQuery);
    if (!error.has_value() && params.contains(queryKey)) {
        if (!resolvedTarget.delegateKey.isEmpty()) {
            error = QCoreApplication::translate("JsBridge",
                                                "findDelegate() and findDelegates() take a view, "
                                                "not a delegate they found");
        }
        else {
            resolvedTarget.delegateQuery = params.take(queryKey).toObject();
        }
    }

    // (4) IPC round-trip + result shaping
    QJSValue result(QJSValue::UndefinedValue);
    if (!error.has_value()) {
        // A hold is part of the action: the timeout is left for finding the target
        timeoutMs += params.value(QLatin1String(ipc::playback::key::kHoldMs)).toInt(0);
        auto requestRes = runner.sendPlaybackRequest(resolvedTarget, spec.command,
                                                     std::move(params), timeoutMs);
        const auto reply = requestRes.first;
        error = std::move(requestRes.second);
        if (!error.has_value() && reply.appClosed && !isAppAction(spec.command)) {
            error
                = QCoreApplication::translate("JsBridge", "AUT '%1' closed while '%2' was pending")
                      .arg(resolvedTarget.appId,
                           QLatin1String(ipc::playback::commandName(spec.command)));
        }

        if (!error.has_value()) {
            const auto makeRef = [&runner, &resolvedTarget](const QString &delegateKey) {
                auto obj = runner.engine_.newObject();
                obj.setProperty(QLatin1String(kTargetRefMark), true);
                obj.setProperty(QLatin1String(kTargetHandleMark),
                                QString::number(resolvedTarget.handleId));
                obj.setProperty(QLatin1String(kTargetPathMark), resolvedTarget.targetPath);
                if (!resolvedTarget.mappingId.isEmpty()) {
                    obj.setProperty(QLatin1String(kTargetMappingIdMark), resolvedTarget.mappingId);
                }
                if (!resolvedTarget.delegateQuery.isEmpty()) {
                    obj.setProperty(QLatin1String(kTargetDelegateQueryMark),
                                    QString::fromUtf8(QJsonDocument(resolvedTarget.delegateQuery)
                                                          .toJson(QJsonDocument::Compact)));
                }
                if (!delegateKey.isEmpty()) {
                    obj.setProperty(QLatin1String(kTargetDelegateKeyMark), delegateKey);
                }
                return obj;
            };
            const auto noKeys = [&spec] {
                Q_ASSERT_X(false, "ActionRunner::run", "the agent answered without delegate keys");
                return QCoreApplication::translate("JsBridge",
                                                   "Internal error: the agent answered %1 without "
                                                   "delegate keys")
                    .arg(QLatin1String(ipc::playback::commandName(spec.command)));
            };
            const auto validKey = [](const QString &key) {
                auto ok = false;
                const auto value = key.toULongLong(&ok);
                return ok && value != 0;
            };
            switch (spec.resultShape) {
            case ResultShape::None:
                break;
            case ResultShape::TargetRef: {
                // findDelegate() answers with the key of the delegate it found
                auto delegateKey = resolvedTarget.delegateKey;
                if (spec.command == ipc::playback::Command::FindDelegate) {
                    delegateKey = reply.result.toObject()
                                      .value(QLatin1String(ipc::playback::key::kDelegateKey))
                                      .toString();
                    if (!validKey(delegateKey)) {
                        error = noKeys();
                        break;
                    }
                }
                result = makeRef(delegateKey);
                break;
            }
            case ResultShape::TargetRefs: {
                const auto keys = reply.result.toObject()
                                      .value(QLatin1String(ipc::playback::key::kDelegateKeys))
                                      .toArray();
                const auto validKeys
                    = !keys.isEmpty()
                      && std::all_of(keys.begin(), keys.end(), [&validKey](const QJsonValue &key) {
                             return validKey(key.toString());
                         });
                if (!validKeys) {
                    error = noKeys();
                    break;
                }
                result = runner.engine_.newArray(static_cast<uint>(keys.size()));
                for (int i = 0; i < keys.size(); ++i) {
                    result.setProperty(static_cast<quint32>(i), makeRef(keys.at(i).toString()));
                }
                break;
            }
            case ResultShape::Custom:
                result = mapResult(reply.result, runner.engine_);
                break;
            default:
                Q_UNREACHABLE();
            }
        }
    }

    // (5) StepReport
    ScriptRunner::StepReport step;
    step.success = !error.has_value();
    step.elapsedMs = timer.elapsed();
    step.apiName = QString::fromLatin1(ipc::playback::commandName(spec.command));
    if (!resolvedTarget.appId.isEmpty()) {
        step.appId = resolvedTarget.appId;
    }
    if (!resolvedTarget.mappingId.isEmpty()) {
        step.mappingId = resolvedTarget.mappingId;
    }
    step.error = std::move(error);
    runner.handleStep(step);

    return result;
}
} // namespace qtiva::playback
