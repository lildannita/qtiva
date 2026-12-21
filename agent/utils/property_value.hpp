#pragma once

#include <QJsonValue>
#include <QMetaEnum>
#include <QString>
#include <QVariant>

#include <optional>

QT_BEGIN_NAMESPACE
class QObject;
class QMetaProperty;
QT_END_NAMESPACE

namespace qtiva::agent::utils {
struct PropertyValue {
    QVariant value;
    std::optional<QMetaEnum> metaEnum;
};

// How a script sees an enum or flags value
enum class EnumForm {
    Number,
    Name,
};

struct ScriptValue {
    QJsonValue value{ QJsonValue::Undefined };
    QString error;

    bool ok() const noexcept
    {
        return error.isEmpty();
    }
};

enum class MatchKind {
    Match,
    Mismatch, // A different value or a different type: a value can still change
    Unsupported, // The actual value has a type scripts cannot compare
    InvalidExpected, // The expected value cannot stand for a value of the actual type
};

struct MatchResult {
    MatchKind kind = MatchKind::Mismatch;
    QString diagnostic;
};

// Nullopt with `error` set if the property is not readable or reading failed
std::optional<PropertyValue> readProperty(const QObject *object, const QMetaProperty &metaProperty,
                                          QString &error);
// A value without a property: a dynamic property, a container element
PropertyValue variantValue(const QVariant &value);
// A declared property or a dynamic one, set with QObject::setProperty().
// Nullopt with `exists` false if there is neither, or with `error` set if
// the property cannot be read.
std::optional<PropertyValue> readNamedProperty(const QObject *object, const QString &name,
                                               bool &exists, QString &error);

ScriptValue toScriptValue(const PropertyValue &value, EnumForm enumForm);
// `expected` is a JSON value from a script: never undefined, numbers finite
MatchResult matchValue(const PropertyValue &actual, const QJsonValue &expected);
// The Qt type of the value for messages, with the key of an enum
QString valueTypeName(const PropertyValue &value);
} // namespace qtiva::agent::utils
