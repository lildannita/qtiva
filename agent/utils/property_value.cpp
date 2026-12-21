#include "property_value.hpp"
#include "meta_enum.hpp"

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaProperty>
#include <QMetaType>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QTime>
#include <QUrl>
#include <QVariantHash>
#include <QVariantList>
#include <QVariantMap>

#include <cmath>
#include <limits>
#include <vector>

namespace {
using qtiva::agent::utils::EnumForm;
using qtiva::agent::utils::MatchKind;
using qtiva::agent::utils::MatchResult;
using qtiva::agent::utils::PropertyValue;
using qtiva::agent::utils::ScriptValue;

// Integers beyond it are not exact in a JS number
constexpr qint64 kMaxSafeInteger = 9007199254740991;

enum class Kind {
    Undefined,
    Null,
    Bool,
    SignedInteger,
    UnsignedInteger,
    Float,
    Double,
    String,
    Url,
    Enum,
    Point,
    PointF,
    Size,
    SizeF,
    Rect,
    RectF,
    Color,
    Date,
    Time,
    DateTime,
    Json,
    List,
    Map,
    Unsupported,
};

bool isNullPointer(const QVariant &value)
{
    const auto type = value.userType();
    if (type == QMetaType::Nullptr) {
        return true;
    }
    if (value.constData() == nullptr) {
        return false;
    }
    // Qt 5 gives a QML null as a null void*
    if (type == QMetaType::VoidStar) {
        return *static_cast<void *const *>(value.constData()) == nullptr;
    }
    if (QMetaType(type).flags() & QMetaType::PointerToQObject) {
        return *static_cast<QObject *const *>(value.constData()) == nullptr;
    }
    return false;
}

Kind kindOf(const PropertyValue &pv)
{
    const auto &value = pv.value;
    if (!value.isValid()) {
        return Kind::Undefined;
    }
    if (pv.metaEnum.has_value() || qtiva::agent::utils::isVariantEnum(value)) {
        return Kind::Enum;
    }
    const auto type = value.userType();
    switch (type) {
    case QMetaType::Bool:
        return Kind::Bool;
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::Short:
    case QMetaType::Int:
    case QMetaType::Long:
    case QMetaType::LongLong:
        return Kind::SignedInteger;
    case QMetaType::UChar:
    case QMetaType::UShort:
    case QMetaType::UInt:
    case QMetaType::ULong:
    case QMetaType::ULongLong:
        return Kind::UnsignedInteger;
    case QMetaType::Float:
        return Kind::Float;
    case QMetaType::Double:
        return Kind::Double;
    case QMetaType::QString:
        return Kind::String;
    case QMetaType::QUrl:
        return Kind::Url;
    case QMetaType::QPoint:
        return Kind::Point;
    case QMetaType::QPointF:
        return Kind::PointF;
    case QMetaType::QSize:
        return Kind::Size;
    case QMetaType::QSizeF:
        return Kind::SizeF;
    case QMetaType::QRect:
        return Kind::Rect;
    case QMetaType::QRectF:
        return Kind::RectF;
    case QMetaType::QColor:
        return Kind::Color;
    case QMetaType::QDate:
        return Kind::Date;
    case QMetaType::QTime:
        return Kind::Time;
    case QMetaType::QDateTime:
        return Kind::DateTime;
    case QMetaType::QStringList:
    case QMetaType::QVariantList:
        return Kind::List;
    case QMetaType::QVariantMap:
    case QMetaType::QVariantHash:
        return Kind::Map;
    default:
        break;
    }
    if (type == qMetaTypeId<QJsonValue>() || type == qMetaTypeId<QJsonArray>()
        || type == qMetaTypeId<QJsonObject>() || type == qMetaTypeId<QJsonDocument>()) {
        return Kind::Json;
    }
    if (isNullPointer(value)) {
        return Kind::Null;
    }
    // A QString or a QByteArray may convert to a list too
    if (type != QMetaType::QByteArray && value.canConvert<QVariantList>()) {
        return Kind::List;
    }
    if (value.canConvert<QVariantMap>()) {
        return Kind::Map;
    }
    return Kind::Unsupported;
}

QString typeNameOf(const QVariant &value)
{
    return QString::fromLatin1(value.typeName());
}

QString unsupportedText(const QVariant &value)
{
    if (QMetaType(value.userType()).flags() & QMetaType::PointerToQObject) {
        return QStringLiteral("a non-null object (%1) is not supported").arg(typeNameOf(value));
    }
    return QStringLiteral("type %1 is not supported").arg(typeNameOf(value));
}

QString enumName(const QMetaEnum &metaEnum)
{
    return QString::fromLatin1(metaEnum.scope()) + QStringLiteral("::")
           + QString::fromLatin1(metaEnum.name());
}

QString enumKey(const QMetaEnum &metaEnum, int value)
{
    if (metaEnum.isFlag()) {
        const auto keys = metaEnum.valueToKeys(value);
        bool ok = false;
        // valueToKeys() drops bits that have no key
        if (keys.isEmpty() || metaEnum.keysToValue(keys.constData(), &ok) != value || !ok) {
            return {};
        }
        return QString::fromUtf8(keys);
    }
    const auto *key = metaEnum.valueToKey(value);
    return key != nullptr ? QString::fromUtf8(key) : QString();
}

QVariantMap mapElements(const QVariant &value)
{
    if (value.userType() == QMetaType::QVariantHash) {
        const auto hash = value.toHash();
        QVariantMap map;
        for (auto it = hash.cbegin(); it != hash.cend(); ++it) {
            map.insert(it.key(), it.value());
        }
        return map;
    }
    return value.value<QVariantMap>();
}

QJsonValue jsonOf(const QVariant &value)
{
    const auto type = value.userType();
    if (type == qMetaTypeId<QJsonArray>()) {
        return value.value<QJsonArray>();
    }
    if (type == qMetaTypeId<QJsonObject>()) {
        return value.value<QJsonObject>();
    }
    if (type == qMetaTypeId<QJsonDocument>()) {
        const auto document = value.value<QJsonDocument>();
        if (document.isArray()) {
            return document.array();
        }
        if (document.isObject()) {
            return document.object();
        }
        return QJsonValue(QJsonValue::Null);
    }
    return value.value<QJsonValue>();
}

MatchResult matchIf(bool equal)
{
    return { equal ? MatchKind::Match : MatchKind::Mismatch, {} };
}

QString unsafeIntegerText(const QString &number)
{
    return QStringLiteral("%1 is outside +-(2^53 - 1), where JS numbers are exact").arg(number);
}

bool isSafeInteger(qint64 value)
{
    return value >= -kMaxSafeInteger && value <= kMaxSafeInteger;
}

bool isSafeInteger(quint64 value)
{
    return value <= static_cast<quint64>(kMaxSafeInteger);
}

std::optional<qint64> expectedInteger(const QJsonValue &expected, MatchResult &result)
{
    result = matchIf(false);
    if (!expected.isDouble()) {
        return std::nullopt;
    }
    const auto number = expected.toDouble();
    if (std::trunc(number) != number) {
        return std::nullopt;
    }
    if (std::abs(number) > static_cast<double>(kMaxSafeInteger)) {
        result
            = { MatchKind::InvalidExpected, unsafeIntegerText(QString::number(number, 'g', 17)) };
        return std::nullopt;
    }
    return static_cast<qint64>(number);
}

template <typename T> MatchResult matchInteger(T actual, const QJsonValue &expected)
{
    if (!isSafeInteger(actual)) {
        return { MatchKind::Unsupported, unsafeIntegerText(QString::number(actual)) };
    }
    MatchResult result;
    const auto expectedValue = expectedInteger(expected, result);
    if (!expectedValue.has_value()) {
        return result;
    }
    // Both are within +-(2^53 - 1) here
    return matchIf(*expectedValue == static_cast<qint64>(actual));
}

MatchResult matchJson(const QJsonValue &actual, const QJsonValue &expected)
{
    if (actual.type() != expected.type()) {
        return matchIf(false);
    }
    if (actual.isArray()) {
        const auto actualArray = actual.toArray();
        const auto expectedArray = expected.toArray();
        if (actualArray.size() != expectedArray.size()) {
            return matchIf(false);
        }
        for (int i = 0; i < actualArray.size(); ++i) {
            if (matchJson(actualArray.at(i), expectedArray.at(i)).kind != MatchKind::Match) {
                return matchIf(false);
            }
        }
        return matchIf(true);
    }
    if (actual.isObject()) {
        const auto actualObject = actual.toObject();
        const auto expectedObject = expected.toObject();
        if (actualObject.size() != expectedObject.size()) {
            return matchIf(false);
        }
        for (auto it = expectedObject.begin(); it != expectedObject.end(); ++it) {
            const auto field = actualObject.value(it.key());
            if (field.isUndefined() || matchJson(field, it.value()).kind != MatchKind::Match) {
                return matchIf(false);
            }
        }
        return matchIf(true);
    }
    return matchIf(actual == expected);
}

MatchResult matchEnum(const PropertyValue &actual, const QJsonValue &expected)
{
    QString error;
    const auto value = qtiva::agent::utils::enumValue(actual.value, actual.metaEnum, error);
    if (!value.has_value()) {
        return { MatchKind::Unsupported, error };
    }
    if (expected.isString()) {
        const auto name = expected.toString();
        if (!actual.metaEnum.has_value()) {
            return { MatchKind::InvalidExpected,
                     QStringLiteral("enum %1 has no key names here, compare it with a number")
                         .arg(typeNameOf(actual.value)) };
        }
        const auto &metaEnum = *actual.metaEnum;
        const auto key = name.toUtf8();
        bool ok = false;
        const auto expectedValue = metaEnum.isFlag() ? metaEnum.keysToValue(key.constData(), &ok)
                                                     : metaEnum.keyToValue(key.constData(), &ok);
        if (!ok) {
            return { MatchKind::InvalidExpected,
                     QStringLiteral("'%1' is not a key of %2").arg(name, enumName(metaEnum)) };
        }
        // QMetaEnum gives unsigned values as an int of the same bits
        return matchIf(expectedValue == static_cast<int>(*value));
    }
    MatchResult result;
    const auto expectedValue = expectedInteger(expected, result);
    if (!expectedValue.has_value()) {
        return result;
    }
    if (actual.metaEnum.has_value() && actual.metaEnum->isFlag()) {
        // getProperty() gives a mask unsigned, JS bit operators give it signed:
        // either is the same 32 bits
        const bool is32Bit = *expectedValue >= std::numeric_limits<qint32>::min()
                             && *expectedValue <= std::numeric_limits<quint32>::max();
        return matchIf(is32Bit
                       && static_cast<quint32>(*expectedValue) == static_cast<quint32>(*value));
    }
    return matchIf(*expectedValue == *value);
}

struct Field {
    const char *name;
    double value;
};

MatchResult matchFields(const QJsonValue &expected, const std::vector<Field> &fields, bool integers)
{
    if (!expected.isObject()) {
        return matchIf(false);
    }
    const auto object = expected.toObject();
    if (object.size() != static_cast<int>(fields.size())) {
        return matchIf(false);
    }
    for (const auto &field : fields) {
        const auto expectedField = object.value(QLatin1String(field.name));
        if (integers) {
            MatchResult result;
            const auto expectedValue = expectedInteger(expectedField, result);
            if (!expectedValue.has_value()) {
                return result;
            }
            if (static_cast<double>(*expectedValue) != field.value) {
                return matchIf(false);
            }
        }
        else if (!expectedField.isDouble() || expectedField.toDouble() != field.value) {
            return matchIf(false);
        }
    }
    return matchIf(true);
}

std::vector<Field> fieldsOf(Kind kind, const QVariant &value)
{
    switch (kind) {
    case Kind::Point:
    case Kind::PointF: {
        const auto p = value.toPointF();
        return { { "x", p.x() }, { "y", p.y() } };
    }
    case Kind::Size:
    case Kind::SizeF: {
        const auto s = value.toSizeF();
        return { { "width", s.width() }, { "height", s.height() } };
    }
    case Kind::Rect:
    case Kind::RectF: {
        const auto r = value.toRectF();
        return { { "x", r.x() }, { "y", r.y() }, { "width", r.width() }, { "height", r.height() } };
    }
    default:
        Q_UNREACHABLE();
    }
    return {};
}

ScriptValue scriptError(const QString &error)
{
    ScriptValue result;
    result.error = error;
    return result;
}

ScriptValue scriptValue(const QJsonValue &value)
{
    ScriptValue result;
    result.value = value;
    return result;
}

ScriptValue finiteNumber(double value, const QVariant &source)
{
    if (!std::isfinite(value)) {
        return scriptError(QStringLiteral("%1 value %2 has no JS number form")
                               .arg(typeNameOf(source), QString::number(value)));
    }
    return scriptValue(value);
}

template <typename T> ScriptValue safeInteger(T value)
{
    if (!isSafeInteger(value)) {
        return scriptError(unsafeIntegerText(QString::number(value)));
    }
    return scriptValue(static_cast<double>(value));
}
} // namespace

namespace qtiva::agent::utils {
PropertyValue variantValue(const QVariant &value)
{
    // A QML var holding a JS object, array or null
    const auto unwrapped
        = value.userType() == qMetaTypeId<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
    if (isVariantEnum(unwrapped)) {
        return { unwrapped, findMetaEnum(unwrapped) };
    }
    return { unwrapped, std::nullopt };
}

std::optional<PropertyValue> readProperty(const QObject *object, const QMetaProperty &metaProperty,
                                          QString &error)
{
    Q_ASSERT(object != nullptr);
    if (!metaProperty.isReadable()) {
        error = QStringLiteral("the property is not readable");
        return std::nullopt;
    }
    const auto read = metaProperty.read(object);
    // Only a QML var, a QVariant property, may hold no value
    if (!read.isValid() && metaProperty.userType() != QMetaType::QVariant) {
        error = QStringLiteral("reading the property failed");
        return std::nullopt;
    }
    auto result = variantValue(read);
    if (metaProperty.isEnumType() || metaProperty.isFlagType()) {
        const auto metaEnum = metaProperty.enumerator();
        if (metaEnum.isValid()) {
            result.metaEnum = metaEnum;
        }
    }
    return result;
}

std::optional<PropertyValue> readNamedProperty(const QObject *object, const QString &name,
                                               bool &exists, QString &error)
{
    Q_ASSERT(object != nullptr);
    const auto key = name.toUtf8();
    const auto *metaObject = object->metaObject();
    const auto index = metaObject->indexOfProperty(key.constData());
    if (index >= 0) {
        exists = true;
        return readProperty(object, metaObject->property(index), error);
    }
    exists = object->dynamicPropertyNames().contains(key);
    if (!exists) {
        return std::nullopt;
    }
    // Qt removes a dynamic property set to an invalid value: this one has a value
    return variantValue(object->property(key.constData()));
}

ScriptValue toScriptValue(const PropertyValue &value, EnumForm enumForm)
{
    const auto &variant = value.value;
    const auto kind = kindOf(value);
    switch (kind) {
    case Kind::Undefined:
        return scriptValue(QJsonValue(QJsonValue::Undefined));
    case Kind::Null:
        return scriptValue(QJsonValue(QJsonValue::Null));
    case Kind::Bool:
        return scriptValue(variant.toBool());
    case Kind::SignedInteger:
        return safeInteger(variant.toLongLong());
    case Kind::UnsignedInteger:
        return safeInteger(variant.toULongLong());
    case Kind::Float: {
        const auto number = variant.value<float>();
        if (!std::isfinite(number)) {
            return finiteNumber(static_cast<double>(number), variant);
        }
        // A compact decimal that reads back as the same float, 6 to 9
        // significant digits, so that 0.3f is given as 0.3 and not as
        // 0.30000001192092896. Rounded up past FLT_MAX, verify() would not take
        // it: the exact value then.
        const auto exact = static_cast<double>(number);
        const auto maxFloat = static_cast<double>(std::numeric_limits<float>::max());
        for (int precision = 6; precision <= 9; ++precision) {
            const auto compact = QString::number(exact, 'g', precision).toDouble();
            if (std::abs(compact) <= maxFloat && static_cast<float>(compact) == number) {
                return scriptValue(compact);
            }
        }
        return scriptValue(exact);
    }
    case Kind::Double:
        return finiteNumber(variant.toDouble(), variant);
    case Kind::String:
        return scriptValue(variant.toString());
    case Kind::Url:
        return scriptValue(variant.toUrl().toString());
    case Kind::Enum: {
        QString error;
        const auto number = enumValue(variant, value.metaEnum, error);
        if (!number.has_value()) {
            return scriptError(error);
        }
        if (enumForm == EnumForm::Name && value.metaEnum.has_value()) {
            const auto key = enumKey(*value.metaEnum, static_cast<int>(*number));
            if (!key.isEmpty()) {
                return scriptValue(key);
            }
        }
        return scriptValue(static_cast<double>(*number));
    }
    case Kind::Point:
    case Kind::PointF:
    case Kind::Size:
    case Kind::SizeF:
    case Kind::Rect:
    case Kind::RectF: {
        QJsonObject object;
        for (const auto &field : fieldsOf(kind, variant)) {
            const auto number = finiteNumber(field.value, variant);
            if (!number.ok()) {
                return number;
            }
            object.insert(QLatin1String(field.name), number.value);
        }
        return scriptValue(object);
    }
    case Kind::Color: {
        const auto color = variant.value<QColor>();
        if (!color.isValid()) {
            return scriptValue(QJsonValue(QJsonValue::Null));
        }
        return scriptValue(color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb));
    }
    case Kind::Date: {
        const auto date = variant.toDate();
        return scriptValue(date.isValid() ? QJsonValue(date.toString(Qt::ISODate))
                                          : QJsonValue(QJsonValue::Null));
    }
    case Kind::Time: {
        const auto time = variant.toTime();
        return scriptValue(time.isValid() ? QJsonValue(time.toString(Qt::ISODateWithMs))
                                          : QJsonValue(QJsonValue::Null));
    }
    case Kind::DateTime: {
        const auto dateTime = variant.toDateTime();
        return scriptValue(dateTime.isValid()
                               ? QJsonValue(dateTime.toUTC().toString(Qt::ISODateWithMs))
                               : QJsonValue(QJsonValue::Null));
    }
    case Kind::Json:
        return scriptValue(jsonOf(variant));
    case Kind::List: {
        QJsonArray array;
        for (const auto &element : variant.value<QVariantList>()) {
            const auto converted = toScriptValue(variantValue(element), enumForm);
            if (!converted.ok()) {
                return converted;
            }
            // JSON has no undefined: an array would get null in its place
            if (converted.value.isUndefined()) {
                return scriptError(QStringLiteral("an array element is undefined"));
            }
            array.append(converted.value);
        }
        return scriptValue(array);
    }
    case Kind::Map: {
        QJsonObject object;
        const auto map = mapElements(variant);
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            const auto converted = toScriptValue(variantValue(it.value()), enumForm);
            if (!converted.ok()) {
                return converted;
            }
            // JSON has no undefined: an object would lose the key
            if (converted.value.isUndefined()) {
                return scriptError(QStringLiteral("object field '%1' is undefined").arg(it.key()));
            }
            object.insert(it.key(), converted.value);
        }
        return scriptValue(object);
    }
    case Kind::Unsupported:
        return scriptError(unsupportedText(variant));
    }
    Q_UNREACHABLE();
    return {};
}

MatchResult matchValue(const PropertyValue &actual, const QJsonValue &expected)
{
    Q_ASSERT(!expected.isUndefined());
    const auto &variant = actual.value;
    const auto kind = kindOf(actual);
    switch (kind) {
    case Kind::Undefined:
        return matchIf(false);
    case Kind::Null:
        return matchIf(expected.isNull());
    case Kind::Bool:
        return matchIf(expected.isBool() && expected.toBool() == variant.toBool());
    case Kind::SignedInteger:
        return matchInteger(variant.toLongLong(), expected);
    case Kind::UnsignedInteger:
        return matchInteger(variant.toULongLong(), expected);
    case Kind::Float: {
        if (!expected.isDouble()) {
            return matchIf(false);
        }
        const auto number = expected.toDouble();
        if (std::abs(number) > static_cast<double>(std::numeric_limits<float>::max())) {
            return matchIf(false);
        }
        return matchIf(static_cast<float>(number) == variant.value<float>());
    }
    case Kind::Double:
        return matchIf(expected.isDouble() && expected.toDouble() == variant.toDouble());
    case Kind::String:
        return matchIf(expected.isString() && expected.toString() == variant.toString());
    case Kind::Url:
        return matchIf(expected.isString() && QUrl(expected.toString()) == variant.toUrl());
    case Kind::Enum:
        return matchEnum(actual, expected);
    case Kind::Point:
    case Kind::Size:
    case Kind::Rect:
        return matchFields(expected, fieldsOf(kind, variant), /*integers=*/true);
    case Kind::PointF:
    case Kind::SizeF:
    case Kind::RectF:
        return matchFields(expected, fieldsOf(kind, variant), /*integers=*/false);
    case Kind::Color: {
        const auto color = variant.value<QColor>();
        if (expected.isNull()) {
            return matchIf(!color.isValid());
        }
        if (!expected.isString()) {
            return matchIf(false);
        }
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
        const auto expectedColor = QColor::fromString(expected.toString());
#else
        QColor expectedColor;
        expectedColor.setNamedColor(expected.toString());
#endif
        if (!expectedColor.isValid()) {
            return { MatchKind::InvalidExpected,
                     QStringLiteral("'%1' is not a color").arg(expected.toString()) };
        }
        return matchIf(color.isValid() && color.rgba() == expectedColor.rgba());
    }
    case Kind::Date: {
        const auto date = variant.toDate();
        if (expected.isNull()) {
            return matchIf(!date.isValid());
        }
        if (!expected.isString()) {
            return matchIf(false);
        }
        const auto expectedDate = QDate::fromString(expected.toString(), Qt::ISODate);
        if (!expectedDate.isValid()) {
            return { MatchKind::InvalidExpected,
                     QStringLiteral("'%1' is not an ISO date").arg(expected.toString()) };
        }
        return matchIf(date == expectedDate);
    }
    case Kind::Time: {
        const auto time = variant.toTime();
        if (expected.isNull()) {
            return matchIf(!time.isValid());
        }
        if (!expected.isString()) {
            return matchIf(false);
        }
        const auto expectedTime = QTime::fromString(expected.toString(), Qt::ISODateWithMs);
        if (!expectedTime.isValid()) {
            return { MatchKind::InvalidExpected,
                     QStringLiteral("'%1' is not an ISO time").arg(expected.toString()) };
        }
        return matchIf(time == expectedTime);
    }
    case Kind::DateTime: {
        const auto dateTime = variant.toDateTime();
        if (expected.isNull()) {
            return matchIf(!dateTime.isValid());
        }
        if (!expected.isString()) {
            return matchIf(false);
        }
        const auto expectedDateTime = QDateTime::fromString(expected.toString(), Qt::ISODateWithMs);
        if (!expectedDateTime.isValid()) {
            return { MatchKind::InvalidExpected,
                     QStringLiteral("'%1' is not an ISO date and time").arg(expected.toString()) };
        }
        // The same moment, whatever the time zone
        return matchIf(dateTime.isValid()
                       && dateTime.toMSecsSinceEpoch() == expectedDateTime.toMSecsSinceEpoch());
    }
    case Kind::Json:
        return matchJson(jsonOf(variant), expected);
    case Kind::List: {
        if (!expected.isArray()) {
            return matchIf(false);
        }
        const auto elements = variant.value<QVariantList>();
        const auto expectedArray = expected.toArray();
        if (elements.size() != expectedArray.size()) {
            return matchIf(false);
        }
        for (int i = 0; i < elements.size(); ++i) {
            const auto result = matchValue(variantValue(elements.at(i)), expectedArray.at(i));
            if (result.kind != MatchKind::Match) {
                return result;
            }
        }
        return matchIf(true);
    }
    case Kind::Map: {
        if (!expected.isObject()) {
            return matchIf(false);
        }
        const auto map = mapElements(variant);
        const auto expectedObject = expected.toObject();
        if (map.size() != expectedObject.size()) {
            return matchIf(false);
        }
        for (auto it = expectedObject.begin(); it != expectedObject.end(); ++it) {
            const auto element = map.constFind(it.key());
            if (element == map.cend()) {
                return matchIf(false);
            }
            const auto result = matchValue(variantValue(element.value()), it.value());
            if (result.kind != MatchKind::Match) {
                return result;
            }
        }
        return matchIf(true);
    }
    case Kind::Unsupported:
        return { MatchKind::Unsupported, unsupportedText(variant) };
    }
    Q_UNREACHABLE();
    return {};
}

QString valueTypeName(const PropertyValue &value)
{
    if (!value.value.isValid()) {
        return {};
    }
    if (value.metaEnum.has_value()) {
        QString error;
        const auto number = enumValue(value.value, value.metaEnum, error);
        const auto key
            = number.has_value() ? enumKey(*value.metaEnum, static_cast<int>(*number)) : QString();
        const auto name = enumName(*value.metaEnum);
        return key.isEmpty() ? name : name + QLatin1Char(' ') + key;
    }
    return typeNameOf(value.value);
}
} // namespace qtiva::agent::utils
