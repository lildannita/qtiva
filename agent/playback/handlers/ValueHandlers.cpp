#include "ValueHandlers.hpp"

#include <QDate>
#include <QDateTime>
#include <QJSEngine>
#include <QJSValue>
#include <QJSValueList>
#include <QJsonValue>
#include <QLatin1String>
#include <QLocale>
#include <QObject>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QStringLiteral>
#include <QTime>
#include <QVariant>

#include "property_writer.hpp"
#include "playback/gestures/mouse_gesture.hpp"
#include "common/change_type.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace {
using namespace qtiva::agent::playback;

void recordUnsupportedClass(QObject *target, ActionOutcome &inner) noexcept
{
    inner.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
    inner.objectClass = QString::fromUtf8(target->metaObject()->className());
}

void recordActionFailed(const QString &diagnostic, ActionOutcome &inner) noexcept
{
    inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
    inner.diagnostic = diagnostic;
}

// ---------------------------------------------------------------------------
// Property write ext helpers
// ---------------------------------------------------------------------------

// Plain QObject::setProperty wrapper for QtWidgets targets
void writeWidgetProperty(QObject *target, const char *prop, const QVariant &value,
                         ActionOutcome &inner) noexcept
{
    // Widgets don't have QML bindings or aliases, so the extra ceremony of QQmlProperty
    // would only pull in Qml dependency for no benefit here
    if (!target->setProperty(prop, value)) {
        recordActionFailed(
            QStringLiteral("setProperty '%1' returned false").arg(QLatin1String(prop)), inner);
    }
}

// ---------------------------------------------------------------------------
// Slot invocation helpers
// ---------------------------------------------------------------------------

// Wraps QMetaObject::invokeMethod with explicit Qt::DirectConnection
template <typename... Args>
void invokeSlot(QObject *target, const char *slot, ActionOutcome &inner, Args &&...args) noexcept
{
    // We are always on the GUI thread inside the dispatch lambda, so AutoConnection
    // would also resolve to direct - but pinning it makes any future misuse from
    // a non-GUI thread fail loudly via Qt's "Qt::DirectConnection cross-thread"
    // warning instead of silently going asynchronous
    const bool ok = QMetaObject::invokeMethod(target, slot, Qt::DirectConnection,
                                              std::forward<Args>(args)...);
    if (!ok) {
        recordActionFailed(
            QStringLiteral("invokeMethod '%1' returned false").arg(QLatin1String(slot)), inner);
    }
}

// Cheap check: does the target have a callable user-defined valueFromText?
bool hasCallableValueFromText(QObject *target) noexcept
{
    auto raw = QQmlProperty::read(target, QStringLiteral("valueFromText"));
    if (!raw.canConvert<QJSValue>()) {
        return false;
    }
    return raw.value<QJSValue>().isCallable();
}

// Invoke a QML SpinBox's `valueFromText` JS function to parse `text` into an integer
std::optional<int> tryValueFromText(QObject *target, const QString &text) noexcept
{
    auto raw = QQmlProperty::read(target, QStringLiteral("valueFromText"));
    if (!raw.canConvert<QJSValue>()) {
        return std::nullopt;
    }
    auto jsFunc = raw.value<QJSValue>();
    if (!jsFunc.isCallable()) {
        return std::nullopt;
    }

    auto *engine = qmlEngine(target);
    if (engine == nullptr) {
        return std::nullopt;
    }

    auto jsLocale = engine->toScriptValue(QLocale::system());
    auto result = jsFunc.call(QJSValueList() << text << jsLocale);
    if (result.isError() || !result.isNumber()) {
        return std::nullopt;
    }
    return result.toInt();
}

// ---------------------------------------------------------------------------
// SetValue dispatch
// ---------------------------------------------------------------------------

void setNumericValue(QObject *target, double value, std::optional<double> secondValue,
                     ActionOutcome &inner) noexcept
{
    using namespace qtiva::agent::playback::handlers;
    if (secondValue.has_value()) {
        // Range slider: only valid when both values are numeric and target is
        // QQuickRangeSlider. Any other class with a second value present is a
        // misuse.
        if (!target->inherits("QQuickRangeSlider")) {
            recordUnsupportedClass(target, inner);
            return;
        }
        invokeSlot(target, "setValues", inner, Q_ARG(double, value), Q_ARG(double, *secondValue));
    }
    else if (target->inherits("QAbstractSlider") || target->inherits("QSpinBox")) {
        // QAbstractSlider / QSpinBox: int-typed setValue slot
        invokeSlot(target, "setValue", inner, Q_ARG(int, static_cast<int>(value)));
    }
    else if (target->inherits("QDoubleSpinBox")) {
        invokeSlot(target, "setValue", inner, Q_ARG(double, value));
    }
    else if (target->inherits("QQuickSlider") || target->inherits("QQuickDial")) {
        writeQuickProperty(target, "value", QVariant(value), inner);
    }
    else if (target->inherits("QQuickScrollBar")) {
        // Scrollbars expose normalised position [0..1], not value
        writeQuickProperty(target, "position", QVariant(value), inner);
    }
    else if (target->inherits("QQuickSpinBox")) {
        // QQuickSpinBox can be a plain int-storage control, or a "decorated"
        // one whose textFromValue / valueFromText pair maps internal int
        // storage onto a displayed value in different units (decimals via
        // a `factor`, percent suffix, currency, etc.).
        //
        // When valueFromText is user-defined, the script-facing number is
        // in the *displayed* unit, so we must round-trip displayed-number
        // -> string -> valueFromText -> internal-int. Writing a plain int
        // here would skip the user's parser and store the wrong unit
        // (e.g. setValue(spin, 1.5) on a factor-100 spinbox would store
        // value=1, displayed back as "0.01").
        //
        // For plain spinboxes (no user-defined valueFromText) the script
        // number IS the internal value - write it directly.
        if (hasCallableValueFromText(target)) {
            // 17 significant digits is enough to round-trip any double
            // through string and back without precision loss
            const auto text = QLocale::system().toString(value, 'g', 17);
            if (const auto v = tryValueFromText(target, text); v.has_value()) {
                writeQuickProperty(target, "value", QVariant(*v), inner);
                return;
            }
            // Defensive: hasCallableValueFromText said yes but the call
            // returned a non-numeric / error result. Fall back to the
            // direct int path rather than silently failing.
        }
        writeQuickProperty(target, "value", QVariant(static_cast<int>(value)), inner);
    }
    else {
        recordUnsupportedClass(target, inner);
    }
}

void setStringValue(QObject *target, const QString &text, ActionOutcome &inner) noexcept
{
    using namespace qtiva::agent::playback::handlers;
    if (target->inherits("QDateTimeEdit")) {
        // Try the most informative parse first (datetime), then fall back
        const auto dateTime = QDateTime::fromString(text, Qt::ISODate);
        if (dateTime.isValid()) {
            invokeSlot(target, "setDateTime", inner, Q_ARG(QDateTime, dateTime));
            return;
        }
        const auto time = QTime::fromString(text, Qt::ISODate);
        if (time.isValid()) {
            invokeSlot(target, "setTime", inner, Q_ARG(QTime, time));
            return;
        }
        const auto date = QDate::fromString(text, Qt::ISODate);
        if (date.isValid()) {
            invokeSlot(target, "setDate", inner, Q_ARG(QDate, date));
            return;
        }
        recordActionFailed(QStringLiteral("'%1' is not a valid ISO date/time/datetime").arg(text),
                           inner);
    }
    else if (target->inherits("QCalendarWidget")) {
        const auto date = QDate::fromString(text, Qt::ISODate);
        if (!date.isValid()) {
            recordActionFailed(QStringLiteral("'%1' is not a valid ISO date").arg(text), inner);
            return;
        }
        invokeSlot(target, "setSelectedDate", inner, Q_ARG(QDate, date));
    }
    else if (target->inherits("QQuickSpinBox")) {
        // Try the user-defined valueFromText formatter first, falling back
        // to plain integer parsing. This way setValue(spin, "50%") works
        // for spinboxes whose textFromValue/valueFromText pair handles
        // suffixes / prefixes / percent etc.
        if (const auto v = tryValueFromText(target, text); v.has_value()) {
            writeQuickProperty(target, "value", QVariant(*v), inner);
            return;
        }
        bool parseOk = false;
        const int intValue = text.toInt(&parseOk);
        if (!parseOk) {
            recordActionFailed(
                QStringLiteral("'%1' is not an integer and valueFromText did not handle it")
                    .arg(text),
                inner);
            return;
        }
        writeQuickProperty(target, "value", QVariant(intValue), inner);
    }
    else {
        recordUnsupportedClass(target, inner);
    }
}

// ---------------------------------------------------------------------------
// ChangeValue dispatch
// ---------------------------------------------------------------------------

bool isWidgetSpinBox(QObject *target) noexcept
{
    return target->inherits("QSpinBox") || target->inherits("QDoubleSpinBox");
}

void changeSliderValue(QObject *target, qtiva::common::ChangeType ct, ActionOutcome &inner) noexcept
{
    // TODO: act as a person does: arrow, Page Up/Down and Home/End keys, or a click on
    // the groove (a page step with Fusion, but the clicked point on macOS)
    // QAbstractSlider exposes value/singleStep/pageStep/minimum/maximum as
    // properties. Compute the new value and call setValue. The slider clamps
    // out-of-range inputs itself; that clamping is intentional Qt semantics
    // and not surfaced as an error here - if a script needs strict equality,
    // it should follow up with verify().
    const auto readInt = [&](const char *prop) -> std::optional<int> {
        const auto v = target->property(prop);
        if (!v.isValid()) {
            recordActionFailed(QStringLiteral("missing property '%1'").arg(QLatin1String(prop)),
                               inner);
            return std::nullopt;
        }
        return v.toInt();
    };

    const auto current = readInt("value");
    if (!current.has_value()) {
        return;
    }
    int next = *current;

    switch (ct) {
    case qtiva::common::ChangeType::Up:
    case qtiva::common::ChangeType::Down:
    case qtiva::common::ChangeType::SingleStepAdd:
    case qtiva::common::ChangeType::SingleStepSub: {
        const auto step = readInt("singleStep");
        if (!step.has_value()) {
            return;
        }
        const bool add
            = ct == qtiva::common::ChangeType::Up || ct == qtiva::common::ChangeType::SingleStepAdd;
        next += add ? *step : -*step;
        break;
    }
    case qtiva::common::ChangeType::PageStepAdd:
    case qtiva::common::ChangeType::PageStepSub: {
        const auto step = readInt("pageStep");
        if (!step.has_value()) {
            return;
        }
        next += (ct == qtiva::common::ChangeType::PageStepAdd ? *step : -*step);
        break;
    }
    case qtiva::common::ChangeType::ToMinimum: {
        const auto m = readInt("minimum");
        if (!m.has_value()) {
            return;
        }
        next = *m;
        break;
    }
    case qtiva::common::ChangeType::ToMaximum: {
        const auto m = readInt("maximum");
        if (!m.has_value()) {
            return;
        }
        next = *m;
        break;
    }
    case qtiva::common::ChangeType::DblUp:
    case qtiva::common::ChangeType::DblDown: {
        inner.errorCode = qtiva::ipc::playback::Error::UnsupportedEnum;
        break;
    }
    }

    invokeSlot(target, "setValue", inner, Q_ARG(int, next));
}

void changeSpinBoxValue(QObject *target, qtiva::common::ChangeType ct, bool isQuick,
                        ActionOutcome &inner) noexcept
{
    bool isUp = false;
    bool isDouble = false;
    switch (ct) {
    case qtiva::common::ChangeType::Up:
        isUp = true;
        break;
    case qtiva::common::ChangeType::DblUp:
        isUp = true;
        isDouble = true;
        break;
    case qtiva::common::ChangeType::Down:
        break;
    case qtiva::common::ChangeType::DblDown:
        isDouble = true;
        break;
    case qtiva::common::ChangeType::SingleStepAdd:
    case qtiva::common::ChangeType::SingleStepSub:
    case qtiva::common::ChangeType::PageStepAdd:
    case qtiva::common::ChangeType::PageStepSub:
    case qtiva::common::ChangeType::ToMinimum:
    case qtiva::common::ChangeType::ToMaximum:
        inner.errorCode = qtiva::ipc::playback::Error::UnsupportedEnum;
        return;
    }

    if (isQuick) {
        // Every style gives the buttons as indicator items: the click goes to the middle of one
        const auto name = QLatin1String(isUp ? "up.indicator" : "down.indicator");
        const auto *indicator = QQmlProperty::read(target, name).value<QQuickItem *>();
        if (indicator == nullptr) {
            recordActionFailed(QStringLiteral("the spin box has no %1").arg(name), inner);
            return;
        }
        const auto center = indicator->mapToItem(qobject_cast<QQuickItem *>(target),
                                                 indicator->boundingRect().center());
        gestures::mouseClickNow(target, Qt::LeftButton, Qt::NoModifier, center.toPoint(), isDouble,
                                inner);
        return;
    }

    // TODO: act as a person does: a click or a double click on the up/down arrow, at the
    // rectangle the style gives for QStyle::SC_SpinBoxUp/SC_SpinBoxDown
    const char *slot = isUp ? "stepUp" : "stepDown";
    invokeSlot(target, slot, inner);
    if (isDouble && inner.ok()) {
        invokeSlot(target, slot, inner);
    }
}
} // namespace

namespace qtiva::agent::playback::handlers {

// ---------------------------------------------------------------------------
// SetValueHandler
// ---------------------------------------------------------------------------

ActionOutcome SetValueHandler::perform(const ActionContext &ctx) noexcept
{
    const auto valueField = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kValue));
    const bool hasSecond
        = ctx.params.contains(QLatin1String(qtiva::ipc::playback::key::kSecondValue));
    const auto secondField
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kSecondValue));
    const auto liveTarget = *ctx.target;

    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(),
        [liveTarget, valueField, hasSecond, secondField](ActionOutcome &inner) {
            auto *const target = liveTarget.get();
            if (target == nullptr) {
                inner.setTargetGone();
                return;
            }

            if (valueField.isString()) {
                if (hasSecond) {
                    inner.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
                    inner.diagnostic
                        = QStringLiteral("second value is not allowed with a string value");
                    return;
                }
                setStringValue(target, valueField.toString(), inner);
                return;
            }
            if (valueField.isDouble()) {
                std::optional<double> second;
                if (hasSecond) {
                    second = secondField.toDouble();
                }
                setNumericValue(target, valueField.toDouble(), second, inner);
                return;
            }

            inner.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
            inner.diagnostic = QStringLiteral("value field is neither number nor string");
        });
}

// ---------------------------------------------------------------------------
// ChangeValueHandler
// ---------------------------------------------------------------------------

ActionOutcome ChangeValueHandler::perform(const ActionContext &ctx) noexcept
{
    const auto ctRaw
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kChangeType)).toInt(-1);
    // TODO: need better check, but now we rely on parse from daemon
    if (ctRaw < static_cast<int>(qtiva::common::ChangeType::Up)
        || ctRaw > static_cast<int>(qtiva::common::ChangeType::ToMaximum)) {
        ActionOutcome res;
        res.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        res.diagnostic = QStringLiteral("change_type %1 is out of range").arg(ctRaw);
        return res;
    }

    const auto ct = static_cast<qtiva::common::ChangeType>(ctRaw);
    const auto liveTarget = *ctx.target;

    return ActionOutcome::dispatch(ctx.guiBridge, ctx.remainingMs(),
                                   [liveTarget, ct](ActionOutcome &inner) {
                                       auto *const target = liveTarget.get();
                                       if (target == nullptr) {
                                           inner.setTargetGone();
                                           return;
                                       }

                                       if (target->inherits("QAbstractSlider")) {
                                           changeSliderValue(target, ct, inner);
                                           return;
                                       }
                                       if (isWidgetSpinBox(target)) {
                                           changeSpinBoxValue(target, ct, /*isQuick=*/false, inner);
                                           return;
                                       }
                                       if (target->inherits("QQuickSpinBox")) {
                                           changeSpinBoxValue(target, ct, /*isQuick=*/true, inner);
                                           return;
                                       }

                                       recordUnsupportedClass(target, inner);
                                   });
}
} // namespace qtiva::agent::playback::handlers