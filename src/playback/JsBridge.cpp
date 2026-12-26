#include "JsBridge.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJSValueIterator>
#include <QTimer>

#include <cmath>
#include <limits>
#include <optional>

#include "ActionRunner.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace qtiva::playback {
namespace {
    // A mouse action takes an optional modifiers string ("Ctrl+Shift") after
    // its other arguments, any of which may be left out: the last passed
    // argument is the modifiers if it is a string. Returns the arguments with
    // that one taken out.
    std::pair<QJSValueList, JsOptError> takeModifiers(QJSValueList args, QJsonObject &out) noexcept
    {
        for (auto i = args.size(); i-- > 0;) {
            const auto &arg = args.at(i);
            if (!argPassed(arg)) {
                continue;
            }
            if (arg.isString()) {
                auto unwrapRes = unwrapModifiers(arg);
                if (unwrapRes.second.has_value()) {
                    return { {}, std::move(unwrapRes.second) };
                }
                out.insert(QLatin1String(ipc::playback::key::kModifiers), unwrapRes.first);
                args[i] = QJSValue();
            }
            break;
        }
        return { std::move(args), std::nullopt };
    }

    // For actions whose only argument is the modifiers string
    JsOptError buildModifiersParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 1);
        auto takeRes = takeModifiers(args, out);
        if (takeRes.second.has_value()) {
            return takeRes.second;
        }
        if (argPassed(takeRes.first.at(0))) {
            return getApiUsageError();
        }
        return std::nullopt;
    }

    JsOptError buildMouseClickParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 4);
        auto takeRes = takeModifiers(args, out);
        if (takeRes.second.has_value()) {
            return takeRes.second;
        }
        const auto &button = takeRes.first.at(0);
        const auto &x = takeRes.first.at(1);
        const auto &y = takeRes.first.at(2);
        // The last slot holds nothing but the modifiers
        if (argPassed(takeRes.first.at(3))) {
            return getApiUsageError();
        }

        int buttonValue = Qt::LeftButton;
        if (argPassed(button)) {
            auto unwrapRes = unwrapMouseButton(button);
            if (unwrapRes.second.has_value()) {
                return unwrapRes.second;
            }
            buttonValue = unwrapRes.first;
        }
        out.insert(QLatin1String(ipc::playback::key::kButton), buttonValue);

        const auto xPassed = argPassed(x);
        const auto yPassed = argPassed(y);
        if (!xPassed && !yPassed) {
            return std::nullopt; // no coordinates - using target centre
        }
        if (!argPassed(button) || !xPassed || !yPassed || !x.isNumber() || !y.isNumber()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kX), x.toInt());
        out.insert(QLatin1String(ipc::playback::key::kY), y.toInt());
        return std::nullopt;
    }

    JsOptError buildTouchParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 2);
        const auto &x = args.at(0);
        const auto &y = args.at(1);
        const auto xPassed = argPassed(x);
        const auto yPassed = argPassed(y);
        if (!xPassed && !yPassed) {
            return std::nullopt; // no position - agent uses target centre
        }
        if (!xPassed || !yPassed || !x.isNumber() || !y.isNumber()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kX), x.toInt());
        out.insert(QLatin1String(ipc::playback::key::kY), y.toInt());
        return std::nullopt;
    }

    // The hold of a press in milliseconds, the last argument of the hold actions
    JsOptError insertHoldMs(const QJSValue &holdMs, QJsonObject &out) noexcept
    {
        if (!argPassed(holdMs) || !holdMs.isNumber() || holdMs.toInt() < 1
            || holdMs.toNumber() != holdMs.toInt()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kHoldMs), holdMs.toInt());
        return std::nullopt;
    }

    JsOptError buildHoldParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 1);
        return insertHoldMs(args.at(0), out);
    }

    JsOptError buildMouseHoldParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 4);
        const auto &x = args.at(1);
        const auto &y = args.at(2);
        if (!argPassed(args.at(0)) || !argPassed(x) || !argPassed(y) || !x.isNumber()
            || !y.isNumber()) {
            return getApiUsageError();
        }
        auto unwrapRes = unwrapMouseButton(args.at(0));
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kButton), unwrapRes.first);
        out.insert(QLatin1String(ipc::playback::key::kX), x.toInt());
        out.insert(QLatin1String(ipc::playback::key::kY), y.toInt());
        return insertHoldMs(args.at(3), out);
    }

    JsOptError buildTouchHoldParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 3);
        const auto &x = args.at(0);
        const auto &y = args.at(1);
        if (!argPassed(x) || !argPassed(y) || !x.isNumber() || !y.isNumber()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kX), x.toInt());
        out.insert(QLatin1String(ipc::playback::key::kY), y.toInt());
        return insertHoldMs(args.at(2), out);
    }

    JsOptError buildSelectByIndexOrText(const QJSValueList &args, QJsonObject &out) noexcept
    {
        // Shared params builder for selectItem / selectTabItem / undoCommand. Accepts:
        //   (target, number)            -> kIndex
        //   (target, string)            -> kTextMatch
        //   (target, string, number)    -> kTextMatch + kIndex (double-check pair)
        Q_ASSERT(args.size() == 2);
        const auto &arg1 = args.at(0);
        const auto &arg2 = args.at(1);
        if (!argPassed(arg1)) {
            return getApiUsageError();
        }
        if (arg1.isNumber()) {
            if (argPassed(arg2)) {
                return getApiUsageError();
            }
            out.insert(QLatin1String(ipc::playback::key::kIndex), arg1.toInt());
            return std::nullopt;
        }
        if (arg1.isString()) {
            out.insert(QLatin1String(ipc::playback::key::kTextMatch), arg1.toString());
            if (argPassed(arg2)) {
                if (!arg2.isNumber()) {
                    return getApiUsageError();
                }
                out.insert(QLatin1String(ipc::playback::key::kIndex), arg2.toInt());
            }
            return std::nullopt;
        }
        return getApiUsageError();
    }

    // A row, a column or one step of a tree path: a whole number >= 0
    bool isViewNumber(const QJSValue &value) noexcept
    {
        if (!value.isNumber()) {
            return false;
        }
        const auto number = value.toNumber();
        return number >= 0 && number <= std::numeric_limits<int>::max()
               && std::floor(number) == number;
    }

    // An item view position: a list row (5), [row, column] for a table, the
    // rows from the root for a tree ([0, 2, 1]). Whether the shape fits the
    // view is checked by the agent, which knows the view.
    std::optional<QJsonValue> unwrapViewPosition(const QJSValue &raw) noexcept
    {
        if (isViewNumber(raw)) {
            return QJsonValue(raw.toInt());
        }
        if (!raw.isArray()) {
            return std::nullopt;
        }
        const auto length = raw.property(QStringLiteral("length")).toInt();
        if (length <= 0) {
            return std::nullopt;
        }
        QJsonArray rows;
        for (int i = 0; i < length; ++i) {
            const auto step = raw.property(static_cast<quint32>(i));
            if (!isViewNumber(step)) {
                return std::nullopt;
            }
            rows.append(step.toInt());
        }
        return QJsonValue(rows);
    }

    // Shared params builder for the commands that address an item view cell.
    // Accepts:
    //   (position)                     -> kIndexPath
    //   (position, column)             -> kIndexPath + kColumn (tree path only)
    //   (text)                         -> kTextMatch
    //   (text, position[, column])     -> kTextMatch + kIndexPath (+ kColumn),
    //                                     the text is checked against the cell
    JsOptError buildViewCellParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 3);
        // A string is always the text, and the position and the column come
        // after it; without the text they take its place
        const auto hasText = args.at(0).isString();
        const auto &position = args.at(hasText ? 1 : 0);
        const auto &column = args.at(hasText ? 2 : 1);
        if (!hasText && argPassed(args.at(2))) {
            return getApiUsageError();
        }

        if (hasText) {
            out.insert(QLatin1String(ipc::playback::key::kTextMatch), args.at(0).toString());
        }
        if (!argPassed(position)) {
            // The text alone stands for the cell, a column needs a position
            if (!hasText || argPassed(column)) {
                return getApiUsageError();
            }
            return std::nullopt;
        }

        const auto path = unwrapViewPosition(position);
        if (!path.has_value()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kIndexPath), *path);

        if (argPassed(column)) {
            // Only a tree path has no room for the column
            if (!path->isArray() || !isViewNumber(column)) {
                return getApiUsageError();
            }
            out.insert(QLatin1String(ipc::playback::key::kColumn), column.toInt());
        }
        return std::nullopt;
    }

    // An optional cell position after the other arguments of a command,
    // (position[, column]) as in delegateClick(). Only numbers: a string
    // there is a mistake, not a text to look the cell up by.
    JsOptError buildOptionalViewPosition(const QJSValue &position, const QJSValue &column,
                                         QJsonObject &out) noexcept
    {
        if (!argPassed(position)) {
            if (argPassed(column)) {
                return getApiUsageError();
            }
            return std::nullopt;
        }
        if (position.isString()) {
            return getApiUsageError();
        }
        return buildViewCellParams({ position, column, QJSValue() }, out);
    }

    // One side of a cell range: "ALL", a number, or [first, last]
    std::optional<QJsonValue> unwrapCellSpan(const QJSValue &raw) noexcept
    {
        if (raw.isString()) {
            if (raw.toString() != QLatin1String(ipc::playback::key::kRangeAll)) {
                return std::nullopt;
            }
            return QJsonValue(QLatin1String(ipc::playback::key::kRangeAll));
        }
        if (isViewNumber(raw)) {
            return QJsonValue(raw.toInt());
        }
        if (!raw.isArray() || raw.property(QStringLiteral("length")).toInt() != 2) {
            return std::nullopt;
        }
        const auto first = raw.property(static_cast<quint32>(0));
        const auto last = raw.property(static_cast<quint32>(1));
        if (!isViewNumber(first) || !isViewNumber(last) || first.toInt() > last.toInt()) {
            return std::nullopt;
        }
        return QJsonValue(QJsonArray{ first.toInt(), last.toInt() });
    }

    // A cell range of setSelection(): {parent: [0, 2], rows: [1, 4],
    // columns: "ALL"}. Rows are required, the parent is a tree path, and
    // whether the keys fit the view is checked by the agent.
    std::optional<QJsonObject> unwrapCellRange(const QJSValue &raw) noexcept
    {
        if (!raw.isObject() || raw.isArray() || raw.isCallable()) {
            return std::nullopt;
        }
        const auto parentKey = QLatin1String(ipc::playback::key::kRangeParent);
        const auto rowsKey = QLatin1String(ipc::playback::key::kRangeRows);
        const auto columnsKey = QLatin1String(ipc::playback::key::kRangeColumns);
        QJsonObject range;
        QJSValueIterator it(raw);
        while (it.hasNext()) {
            it.next();
            const auto name = it.name();
            std::optional<QJsonValue> value;
            if (name == parentKey) {
                // The path of a parent is an array even for one level
                if (it.value().isArray()) {
                    value = unwrapViewPosition(it.value());
                }
            }
            else if (name == rowsKey || name == columnsKey) {
                value = unwrapCellSpan(it.value());
            }
            if (!value.has_value()) {
                return std::nullopt;
            }
            range.insert(name, *value);
        }
        if (!range.contains(rowsKey)) {
            return std::nullopt;
        }
        return range;
    }

    // setSelection(cells[, current[, column]]): a non-empty array of cell
    // ranges, then the current cell, a position as in delegateClick()
    JsOptError buildSelectionParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 3);
        const auto &cells = args.at(0);
        if (!cells.isArray()) {
            return getApiUsageError();
        }
        const auto length = cells.property(QStringLiteral("length")).toInt();
        if (length <= 0) {
            return getApiUsageError();
        }
        QJsonArray ranges;
        for (int i = 0; i < length; ++i) {
            const auto range = unwrapCellRange(cells.property(static_cast<quint32>(i)));
            if (!range.has_value()) {
                return getApiUsageError();
            }
            ranges.append(*range);
        }
        out.insert(QLatin1String(ipc::playback::key::kCells), ranges);

        return buildOptionalViewPosition(args.at(1), args.at(2), out);
    }

    JsOptError buildTreeNodeParams(const QJSValueList &args, QJsonObject &out) noexcept
    {
        // A node expands as a whole row: a column is a mistake in the script
        auto error = buildViewCellParams(args, out);
        if (!error.has_value() && out.contains(QLatin1String(ipc::playback::key::kColumn))) {
            return getApiUsageError();
        }
        return error;
    }

    // The expected value of verify() as JSON: null, a bool, a finite number,
    // a string, or arrays and plain objects of them
    std::optional<QJsonValue> unwrapExpectedValue(const QJSValue &raw, int depth = 0) noexcept
    {
        // Deep enough for any real value, and a cycle in it ends here
        constexpr int kMaxExpectedDepth = 64;
        if (depth > kMaxExpectedDepth) {
            return std::nullopt;
        }
        if (raw.isNull()) {
            return QJsonValue(QJsonValue::Null);
        }
        if (raw.isBool()) {
            return QJsonValue(raw.toBool());
        }
        if (raw.isNumber()) {
            const auto number = raw.toNumber();
            if (!std::isfinite(number)) {
                return std::nullopt;
            }
            return QJsonValue(number);
        }
        if (raw.isString()) {
            return QJsonValue(raw.toString());
        }
        if (raw.isArray()) {
            const auto length = raw.property(QStringLiteral("length")).toUInt();
            QJsonArray array;
            for (quint32 i = 0; i < length; ++i) {
                const auto element = unwrapExpectedValue(raw.property(i), depth + 1);
                if (!element.has_value()) {
                    return std::nullopt;
                }
                array.append(*element);
            }
            return QJsonValue(array);
        }
        const bool plainObject = raw.isObject() && !raw.isCallable() && !raw.isDate()
                                 && !raw.isRegExp() && !raw.isQObject() && !raw.isQMetaObject()
                                 && !raw.hasProperty(QLatin1String(kTargetRefMark))
                                 && !raw.hasProperty(QLatin1String(kAppHandleMark));
        if (!plainObject) {
            // undefined, a function, a Date, a target reference
            return std::nullopt;
        }
        QJsonObject object;
        QJSValueIterator it(raw);
        while (it.hasNext()) {
            it.next();
            const auto field = unwrapExpectedValue(it.value(), depth + 1);
            if (!field.has_value()) {
                return std::nullopt;
            }
            object.insert(it.name(), *field);
        }
        return QJsonValue(object);
    }

    JsOptError buildDelegateQueryParams(const char *function, const QJSValueList &args,
                                        QJsonObject &out) noexcept
    {
        Q_ASSERT(args.size() == 1);
        const auto query = unwrapExpectedValue(args.at(0)).value_or(QJsonValue()).toObject();
        if (query.isEmpty() || query.contains(QString())) {
            return QCoreApplication::translate(
                       "JsBridge",
                       "%1 expects a non-empty object of property values, each null, a bool, a "
                       "finite number, a string, or an array or a plain object of them")
                .arg(QLatin1String(function));
        }
        out.insert(QLatin1String(ipc::playback::key::kDelegateQuery), query);
        return std::nullopt;
    }

    QJSValue mapStringResult(const QJsonValue &reply, QJSEngine &engine) noexcept
    {
        Q_UNUSED(engine);
        Q_ASSERT(reply.isString());
        return QJSValue(reply.toString());
    }
} // namespace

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

QJSValue JsBridge::appState(const QJSValue &handle) noexcept
{
    auto [id, error] = unwrapHandleId(handle, true);
    if (!error.has_value() && !runner_.handles_.contains(id)) {
        error = QCoreApplication::translate("JsBridge", "Invalid application handle");
    }

    ScriptRunner::StepReport step;
    step.apiName = QStringLiteral("appState");
    std::optional<ScriptRunner::AppState> state;
    if (!error.has_value()) {
        // Between commands the daemon handles no events: let it see an exit that has
        // already happened
        QCoreApplication::processEvents();
        auto &handleState = runner_.handles_[id];
        step.appId = handleState.appId;
        state = runner_.appStateOf(handleState.instanceId);
        if (*state == ScriptRunner::AppState::Failed) {
            handleState.active = false;
        }
    }
    step.success = !error.has_value();
    step.error = std::move(error);
    runner_.handleStep(step);

    if (!state.has_value()) {
        return QJSValue(QJSValue::UndefinedValue);
    }
    return QJSValue(static_cast<int>(*state));
}

QJSValue JsBridge::appPlatform(const QJSValue &handle) noexcept
{
    auto [id, error] = unwrapHandleId(handle, true);
    if (!error.has_value() && !runner_.handles_.contains(id)) {
        error = QCoreApplication::translate("JsBridge", "Invalid application handle");
    }

    ScriptRunner::StepReport step;
    step.apiName = QStringLiteral("appPlatform");
    QJSValue platform(QJSValue::UndefinedValue);
    if (!error.has_value()) {
        const auto state = runner_.handles_.value(id);
        step.appId = state.appId;
        platform = QJSValue(static_cast<int>(state.platform));
    }
    step.success = !error.has_value();
    step.error = std::move(error);
    runner_.handleStep(step);
    return platform;
}

void JsBridge::waitForClose(const QJSValue &handle, const QJSValue &timeout) noexcept
{
    QElapsedTimer timer;
    timer.start();

    auto [id, error] = unwrapHandleId(handle, true);
    auto timeoutMs = runner_.defaultTimeoutMs_;
    if (!error.has_value() && argPassed(timeout)) {
        if (timeout.isNumber()) {
            auto unwrapRes = unwrapJsTimeout(timeout);
            timeoutMs = unwrapRes.first;
            error = std::move(unwrapRes.second);
        }
        else {
            error = getApiUsageError();
        }
    }
    if (!error.has_value()) {
        error = runner_.waitForCloseImpl(id, timeoutMs);
    }

    ScriptRunner::StepReport step;
    step.success = !error.has_value();
    step.elapsedMs = timer.elapsed();
    step.apiName = QStringLiteral("waitForClose");
    if (runner_.handles_.contains(id)) {
        step.appId = runner_.handles_.value(id).appId;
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

QJSValue JsBridge::findDelegate(const QJSValue &target, const QJSValue &query,
                                const QJSValue &timeout) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::FindDelegate,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::Accepted,
        ResultShape::TargetRef,
    };
    static const ParamsBuilder buildParams = [](const QJSValueList &args, QJsonObject &out) {
        return buildDelegateQueryParams("findDelegate()", args, out);
    };
    return ActionRunner::run(runner_, spec, target, { query }, timeout, buildParams, {});
}

QJSValue JsBridge::findDelegates(const QJSValue &target, const QJSValue &query,
                                 const QJSValue &timeout) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::FindDelegates,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::Accepted,
        ResultShape::TargetRefs,
    };
    static const ParamsBuilder buildParams = [](const QJSValueList &args, QJsonObject &out) {
        return buildDelegateQueryParams("findDelegates()", args, out);
    };
    return ActionRunner::run(runner_, spec, target, { query }, timeout, buildParams, {});
}

void JsBridge::buttonClick(const QJSValue &target, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ButtonClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildModifiersParams;
    ActionRunner::run(runner_, spec, target, { modifiers }, QJSValue(), buildParams, {});
}

void JsBridge::buttonDblClick(const QJSValue &target, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ButtonDblClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildModifiersParams;
    ActionRunner::run(runner_, spec, target, { modifiers }, QJSValue(), buildParams, {});
}

void JsBridge::buttonPress(const QJSValue &target, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ButtonPress,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildModifiersParams;
    ActionRunner::run(runner_, spec, target, { modifiers }, QJSValue(), buildParams, {});
}

void JsBridge::buttonHold(const QJSValue &target, const QJSValue &holdMs) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ButtonHold,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildHoldParams;
    ActionRunner::run(runner_, spec, target, { holdMs }, QJSValue(), buildParams, {});
}

void JsBridge::checkButton(const QJSValue &target, const QJSValue &checked) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::CheckButton,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        const auto &checked = args.at(0);
        if (argPassed(checked) && checked.isBool()) {
            out.insert(QLatin1String(ipc::playback::key::kChecked), checked.toBool());
            return std::nullopt;
        }
        // CheckState.* for tristate check boxes
        if (argPassed(checked) && checked.isNumber()) {
            const auto state = checked.toInt();
            if (checked.toNumber() == state && state >= Qt::Unchecked && state <= Qt::Checked) {
                out.insert(QLatin1String(ipc::playback::key::kCheckState), state);
                return std::nullopt;
            }
        }
        return getApiUsageError();
    };
    ActionRunner::run(runner_, spec, target, { checked }, QJSValue(), buildParams, {});
}

void JsBridge::mouseClick(const QJSValue &target, const QJSValue &button, const QJSValue &x,
                          const QJSValue &y, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildMouseClickParams;
    ActionRunner::run(runner_, spec, target, { button, x, y, modifiers }, QJSValue(), buildParams,
                      {});
}

void JsBridge::mouseDblClick(const QJSValue &target, const QJSValue &button, const QJSValue &x,
                             const QJSValue &y, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseDblClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildMouseClickParams;
    ActionRunner::run(runner_, spec, target, { button, x, y, modifiers }, QJSValue(), buildParams,
                      {});
}

void JsBridge::mouseAreaClick(const QJSValue &target, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseAreaClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildModifiersParams;
    ActionRunner::run(runner_, spec, target, { modifiers }, QJSValue(), buildParams, {});
}

void JsBridge::mouseAreaDblClick(const QJSValue &target, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseAreaDblClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildModifiersParams;
    ActionRunner::run(runner_, spec, target, { modifiers }, QJSValue(), buildParams, {});
}

void JsBridge::mouseAreaPress(const QJSValue &target, const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseAreaPress,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildModifiersParams;
    ActionRunner::run(runner_, spec, target, { modifiers }, QJSValue(), buildParams, {});
}

void JsBridge::mouseAreaHold(const QJSValue &target, const QJSValue &holdMs) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseAreaHold,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildHoldParams;
    ActionRunner::run(runner_, spec, target, { holdMs }, QJSValue(), buildParams, {});
}

void JsBridge::mouseHold(const QJSValue &target, const QJSValue &button, const QJSValue &x,
                         const QJSValue &y, const QJSValue &holdMs) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::MouseHold,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildMouseHoldParams;
    ActionRunner::run(runner_, spec, target, { button, x, y, holdMs }, QJSValue(), buildParams, {});
}

void JsBridge::touchHold(const QJSValue &target, const QJSValue &x, const QJSValue &y,
                         const QJSValue &holdMs) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::TouchHold,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildTouchHoldParams;
    ActionRunner::run(runner_, spec, target, { x, y, holdMs }, QJSValue(), buildParams, {});
}

void JsBridge::clickOutside(const QJSValue &target, const QJSValue &button) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ClickOutside,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        int buttonValue = Qt::LeftButton;
        if (argPassed(args.at(0))) {
            auto unwrapRes = unwrapMouseButton(args.at(0));
            if (unwrapRes.second.has_value()) {
                return unwrapRes.second;
            }
            buttonValue = unwrapRes.first;
        }
        out.insert(QLatin1String(ipc::playback::key::kButton), buttonValue);
        return std::nullopt;
    };
    ActionRunner::run(runner_, spec, target, { button }, QJSValue(), buildParams, {});
}

void JsBridge::touchClick(const QJSValue &target, const QJSValue &x, const QJSValue &y) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::TouchClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildTouchParams;
    ActionRunner::run(runner_, spec, target, { x, y }, QJSValue(), buildParams, {});
}

void JsBridge::touchDblClick(const QJSValue &target, const QJSValue &x, const QJSValue &y) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::TouchDblClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildTouchParams;
    ActionRunner::run(runner_, spec, target, { x, y }, QJSValue(), buildParams, {});
}

void JsBridge::setText(const QJSValue &target, const QJSValue &text, const QJSValue &position,
                       const QJSValue &column) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::SetText,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    // A cell position makes the target an item view: the text goes to the
    // editor open on that cell
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 3);
        auto unwrapRes = unwrapString(args.at(0), /*nonEmpty=*/false);
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kText), unwrapRes.first);
        return buildOptionalViewPosition(args.at(1), args.at(2), out);
    };
    ActionRunner::run(runner_, spec, target, { text, position, column }, QJSValue(), buildParams,
                      {});
}

void JsBridge::typeText(const QJSValue &target, const QJSValue &text, const QJSValue &position,
                        const QJSValue &column) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::TypeText,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    // A cell position makes the target an item view: the text goes to the
    // editor open on that cell
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 3);
        auto unwrapRes = unwrapString(args.at(0), /*nonEmpty=*/false);
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kText), unwrapRes.first);
        return buildOptionalViewPosition(args.at(1), args.at(2), out);
    };
    ActionRunner::run(runner_, spec, target, { text, position, column }, QJSValue(), buildParams,
                      {});
}

void JsBridge::keyEvent(const QJSValue &target, const QJSValue &key, const QJSValue &position,
                        const QJSValue &column) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::KeyEvent,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    // A cell position makes the target an item view: the key goes to the
    // editor open on that cell
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 3);
        auto unwrapRes = unwrapString(args.at(0), /*nonEmpty=*/true);
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kKey), unwrapRes.first);
        return buildOptionalViewPosition(args.at(1), args.at(2), out);
    };
    ActionRunner::run(runner_, spec, target, { key, position, column }, QJSValue(), buildParams,
                      {});
}

void JsBridge::setValue(const QJSValue &target, const QJSValue &value,
                        const QJSValue &second) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::SetValue,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 2);
        const auto &val = args.at(0);
        const auto &snd = args.at(1);

        if (!argPassed(val)) {
            return getApiUsageError();
        }
        // Number value: optional second value (range slider)
        if (val.isNumber()) {
            out.insert(QLatin1String(ipc::playback::key::kValue), val.toNumber());
            if (argPassed(snd)) {
                if (!snd.isNumber()) {
                    return getApiUsageError();
                }
                out.insert(QLatin1String(ipc::playback::key::kSecondValue), snd.toNumber());
            }
            return std::nullopt;
        }
        // String value (date/time): second value is meaningless here.
        if (val.isString()) {
            if (argPassed(snd)) {
                return getApiUsageError();
            }
            const auto s = val.toString();
            if (s.isEmpty()) {
                return getApiUsageError();
            }
            out.insert(QLatin1String(ipc::playback::key::kValue), s);
            return std::nullopt;
        }
        return getApiUsageError();
    };
    ActionRunner::run(runner_, spec, target, { value, second }, QJSValue(), buildParams, {});
}

void JsBridge::changeValue(const QJSValue &target, const QJSValue &changeType) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ChangeValue,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        auto unwrapRes = unwrapChangeType(args.at(0));
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kChangeType), unwrapRes.first);
        return std::nullopt;
    };
    ActionRunner::run(runner_, spec, target, { changeType }, QJSValue(), buildParams, {});
}

QJSValue JsBridge::getProperty(const QJSValue &target, const QJSValue &property) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::GetProperty,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::Custom,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        auto unwrapRes = unwrapString(args.at(0), /*nonEmpty=*/true);
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kProperty), unwrapRes.first);
        return std::nullopt;
    };
    static const ResultMapper mapResult
        = [](const QJsonValue &reply, QJSEngine &engine) -> QJSValue {
        // No result: the object has no such property
        if (reply.isUndefined()) {
            return QJSValue(QJSValue::UndefinedValue);
        }
        return engine.toScriptValue(reply);
    };
    return ActionRunner::run(runner_, spec, target, { property }, QJSValue(), buildParams,
                             mapResult);
}

QJSValue JsBridge::getAppEnv(const QJSValue &arg1, const QJSValue &arg2) noexcept
{
    const auto hasApp = argPassed(arg2);
    const CallSpec spec{
        ipc::playback::Command::GetAppEnv,
        hasApp ? TargetSource::App : TargetSource::Targetless,
        TimeoutPolicy::NotAccepted,
        ResultShape::Custom,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        auto unwrapRes = unwrapString(args.at(0), /*nonEmpty=*/true);
        if (unwrapRes.second.has_value()) {
            return unwrapRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kVariable), unwrapRes.first);
        return std::nullopt;
    };
    static const ResultMapper mapResult
        = [](const QJsonValue &reply, QJSEngine &engine) -> QJSValue {
        Q_UNUSED(engine);
        if (reply.isNull() || reply.isUndefined()) {
            return QJSValue(QJSValue::UndefinedValue);
        }
        Q_ASSERT(reply.isString());
        return QJSValue(reply.toString());
    };
    return ActionRunner::run(runner_, spec, hasApp ? arg1 : QJSValue(), { hasApp ? arg2 : arg1 },
                             QJSValue(), buildParams, mapResult);
}

QJSValue JsBridge::appLocale(const QJSValue &app) noexcept
{
    const CallSpec spec{
        ipc::playback::Command::AppLocale,
        argPassed(app) ? TargetSource::App : TargetSource::Targetless,
        TimeoutPolicy::NotAccepted,
        ResultShape::Custom,
    };
    return ActionRunner::run(runner_, spec, app, {}, QJSValue(), {}, mapStringResult);
}

QJSValue JsBridge::appTranslate(const QJSValue &arg1, const QJSValue &arg2,
                                const QJSValue &arg3) noexcept
{
    const auto hasApp = argPassed(arg3);
    const CallSpec spec{
        ipc::playback::Command::AppTranslate,
        hasApp ? TargetSource::App : TargetSource::Targetless,
        TimeoutPolicy::NotAccepted,
        ResultShape::Custom,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 2);
        auto contextRes = unwrapString(args.at(0), /*nonEmpty=*/true);
        if (contextRes.second.has_value()) {
            return contextRes.second;
        }
        auto textRes = unwrapString(args.at(1), /*nonEmpty=*/true);
        if (textRes.second.has_value()) {
            return textRes.second;
        }
        out.insert(QLatin1String(ipc::playback::key::kContext), contextRes.first);
        out.insert(QLatin1String(ipc::playback::key::kText), textRes.first);
        return std::nullopt;
    };
    const auto args = hasApp ? QJSValueList{ arg2, arg3 } : QJSValueList{ arg1, arg2 };
    return ActionRunner::run(runner_, spec, hasApp ? arg1 : QJSValue(), args, QJSValue(),
                             buildParams, mapStringResult);
}

void JsBridge::verify(const QJSValue &target, const QJSValue &property, const QJSValue &expected,
                      const QJSValue &timeout) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::Verify,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::Accepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 2);
        auto propRes = unwrapString(args.at(0), /*nonEmpty=*/true);
        if (propRes.second.has_value()) {
            return propRes.second;
        }
        const auto expected = unwrapExpectedValue(args.at(1));
        if (!expected.has_value()) {
            return QCoreApplication::translate(
                "JsBridge", "verify() expects null, a bool, a finite number, a string, or an "
                            "array or a plain object of them");
        }
        out.insert(QLatin1String(ipc::playback::key::kProperty), propRes.first);
        out.insert(QLatin1String(ipc::playback::key::kExpected), *expected);
        return std::nullopt;
    };
    ActionRunner::run(runner_, spec, target, { property, expected }, timeout, buildParams, {});
}

void JsBridge::closeDialog(const QJSValue &target) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::CloseDialog,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    ActionRunner::run(runner_, spec, target, {}, QJSValue(), {}, {});
}

void JsBridge::closeWindow(const QJSValue &target) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::CloseWindow,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    ActionRunner::run(runner_, spec, target, {}, QJSValue(), {}, {});
}

void JsBridge::wheelEvent(const QJSValue &target, const QJSValue &deltaX, const QJSValue &deltaY,
                          const QJSValue &angleDeltaX, const QJSValue &angleDeltaY,
                          const QJSValue &modifiers) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::WheelEvent,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 5);
        auto takeRes = takeModifiers(args, out);
        if (takeRes.second.has_value()) {
            return takeRes.second;
        }
        const auto &deltaX = takeRes.first.at(0);
        const auto &deltaY = takeRes.first.at(1);
        const auto &angleDeltaX = takeRes.first.at(2);
        const auto &angleDeltaY = takeRes.first.at(3);
        // The last slot holds nothing but the modifiers
        if (argPassed(takeRes.first.at(4))) {
            return getApiUsageError();
        }
        // Pixel deltas are required integers. Passing 0 is fine, that's
        // how a script targets a single axis. NaN / strings / undefined
        // are not - this catches typos and missing args.
        if (!argPassed(deltaX) || !deltaX.isNumber() || !argPassed(deltaY) || !deltaY.isNumber()) {
            return getApiUsageError();
        }
        // Angle deltas are optional, but only as a pair; omitted means 0.
        const auto anglePassed = argPassed(angleDeltaX) || argPassed(angleDeltaY);
        if (anglePassed && (!angleDeltaX.isNumber() || !angleDeltaY.isNumber())) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kDeltaX), deltaX.toInt());
        out.insert(QLatin1String(ipc::playback::key::kDeltaY), deltaY.toInt());
        out.insert(QLatin1String(ipc::playback::key::kAngleDeltaX),
                   anglePassed ? angleDeltaX.toInt() : 0);
        out.insert(QLatin1String(ipc::playback::key::kAngleDeltaY),
                   anglePassed ? angleDeltaY.toInt() : 0);
        return std::nullopt;
    };
    ActionRunner::run(runner_, spec, target,
                      { deltaX, deltaY, angleDeltaX, angleDeltaY, modifiers }, QJSValue(),
                      buildParams, {});
}

void JsBridge::selectItem(const QJSValue &target, const QJSValue &arg1,
                          const QJSValue &arg2) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::SelectItem,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildSelectByIndexOrText;
    ActionRunner::run(runner_, spec, target, { arg1, arg2 }, QJSValue(), buildParams, {});
}

void JsBridge::selectTabItem(const QJSValue &target, const QJSValue &arg1,
                             const QJSValue &arg2) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::SelectTabItem,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildSelectByIndexOrText;
    ActionRunner::run(runner_, spec, target, { arg1, arg2 }, QJSValue(), buildParams, {});
}

void JsBridge::selectViewItem(const QJSValue &target, const QJSValue &index) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::SelectViewItem,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        const auto &idx = args.at(0);
        if (!argPassed(idx) || !idx.isNumber()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kIndex), idx.toInt());
        return std::nullopt;
    };
    ActionRunner::run(runner_, spec, target, { index }, QJSValue(), buildParams, {});
}

void JsBridge::delegateClick(const QJSValue &target, const QJSValue &arg1, const QJSValue &arg2,
                             const QJSValue &arg3) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::DelegateClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildViewCellParams;
    ActionRunner::run(runner_, spec, target, { arg1, arg2, arg3 }, QJSValue(), buildParams, {});
}

void JsBridge::delegateDblClick(const QJSValue &target, const QJSValue &arg1, const QJSValue &arg2,
                                const QJSValue &arg3) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::DelegateDblClick,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildViewCellParams;
    ActionRunner::run(runner_, spec, target, { arg1, arg2, arg3 }, QJSValue(), buildParams, {});
}

void JsBridge::expandDelegate(const QJSValue &target, const QJSValue &arg1, const QJSValue &arg2,
                              const QJSValue &arg3) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ExpandDelegate,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildTreeNodeParams;
    ActionRunner::run(runner_, spec, target, { arg1, arg2, arg3 }, QJSValue(), buildParams, {});
}

void JsBridge::collapseDelegate(const QJSValue &target, const QJSValue &arg1, const QJSValue &arg2,
                                const QJSValue &arg3) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::CollapseDelegate,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildTreeNodeParams;
    ActionRunner::run(runner_, spec, target, { arg1, arg2, arg3 }, QJSValue(), buildParams, {});
}

void JsBridge::triggerAction(const QJSValue &target, const QJSValue &checked) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::TriggerAction,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    // The state to leave a checkable action in, when given
    static const ParamsBuilder buildParams
        = [](const QJSValueList &args, QJsonObject &out) -> JsOptError {
        Q_ASSERT(args.size() == 1);
        const auto &checked = args.at(0);
        if (!argPassed(checked)) {
            return std::nullopt;
        }
        if (!checked.isBool()) {
            return getApiUsageError();
        }
        out.insert(QLatin1String(ipc::playback::key::kChecked), checked.toBool());
        return std::nullopt;
    };
    ActionRunner::run(runner_, spec, target, { checked }, QJSValue(), buildParams, {});
}

void JsBridge::undoCommand(const QJSValue &target, const QJSValue &arg1,
                           const QJSValue &arg2) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::UndoCommand,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildSelectByIndexOrText;
    ActionRunner::run(runner_, spec, target, { arg1, arg2 }, QJSValue(), buildParams, {});
}

void JsBridge::setSelection(const QJSValue &target, const QJSValue &cells, const QJSValue &arg2,
                            const QJSValue &arg3) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::SetSelection,
        TargetSource::TargetRefOrMapping,
        TimeoutPolicy::NotAccepted,
        ResultShape::None,
    };
    static const ParamsBuilder buildParams = &buildSelectionParams;
    ActionRunner::run(runner_, spec, target, { cells, arg2, arg3 }, QJSValue(), buildParams, {});
}

void JsBridge::clearSelection(const QJSValue &target) noexcept
{
    static const CallSpec spec{
        ipc::playback::Command::ClearSelection,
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

QJSValue JsBridge::getEnv(const QJSValue &variable) noexcept
{
    const auto [name, error] = unwrapString(variable, /*nonEmpty=*/true);
    if (error.has_value()) {
        runner_.handleError(*error);
        return QJSValue(QJSValue::UndefinedValue);
    }

    const auto rawName = name.toUtf8();
    if (!qEnvironmentVariableIsSet(rawName.constData())) {
        return QJSValue(QJSValue::UndefinedValue);
    }
    return QJSValue(qEnvironmentVariable(rawName.constData()));
}

void JsBridge::setEnv(const QJSValue &variable, const QJSValue &value) noexcept
{
    auto [name, error] = unwrapString(variable, /*nonEmpty=*/true);
    if (!error.has_value()) {
        auto valueRes = unwrapString(value, /*nonEmpty=*/false);
        error = valueRes.second.has_value() ? std::move(valueRes.second)
                                            : runner_.changeEnv(name, valueRes.first);
    }
    if (error.has_value()) {
        runner_.handleError(*error);
    }
}

void JsBridge::unsetEnv(const QJSValue &variable) noexcept
{
    auto [name, error] = unwrapString(variable, /*nonEmpty=*/true);
    if (!error.has_value()) {
        error = runner_.changeEnv(name, std::nullopt);
    }
    if (error.has_value()) {
        runner_.handleError(*error);
    }
}

void JsBridge::assertCondition(const QJSValue &condition, const QJSValue &message) noexcept
{
    ScriptRunner::StepReport step;
    step.apiName = QStringLiteral("assert");
    // Only a bool: a truthy number or an undefined value from a typo would
    // pass or fail silently
    if (!condition.isBool()) {
        const auto type = condition.isUndefined() ? "undefined"
                          : condition.isNull()    ? "null"
                          : condition.isNumber()  ? "number"
                          : condition.isString()  ? "string"
                          : condition.isArray()   ? "array"
                                                  : "object";
        step.error = QCoreApplication::translate("JsBridge", "assert() expects a bool, got %1")
                         .arg(QLatin1String(type));
    }
    else if (!message.isUndefined() && !message.isString()) {
        step.error
            = QCoreApplication::translate("JsBridge", "assert() expects a string as its message");
    }
    else if (!condition.toBool()) {
        step.error = message.isUndefined()
                         ? QCoreApplication::translate("JsBridge", "assert() failed")
                         : QCoreApplication::translate("JsBridge", "assert() failed: %1")
                               .arg(message.toString());
    }
    step.success = !step.error.has_value();
    runner_.handleStep(step);
}
} // namespace qtiva::playback
