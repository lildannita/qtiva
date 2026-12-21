#pragma once

#include <QMetaEnum>
#include <QString>

#include <optional>

QT_BEGIN_NAMESPACE
class QVariant;
QT_END_NAMESPACE

namespace qtiva::agent::utils {
// Whether the variant's own metatype is an enumeration
bool isVariantEnum(const QVariant &value);
// The QMetaEnum of an enum variant, looked up by its type name or by
// `canonicalTypeName` if given
std::optional<QMetaEnum> findMetaEnum(const QVariant &value,
                                      const char *canonicalTypeName = nullptr);
// The value of an enum or flags variant: flags unsigned, 4-byte enums as
// int, as QMetaEnum gives them. Nullopt with `error` set for 64-bit enums
// and for small ones Qt 5 cannot tell the sign of.
std::optional<qint64> enumValue(const QVariant &value, const std::optional<QMetaEnum> &metaEnum,
                                QString &error);
} // namespace qtiva::agent::utils
