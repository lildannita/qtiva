#pragma once

#include <QtGlobal>

QT_BEGIN_NAMESPACE
class QObject;
class QMetaProperty;
class QVariant;
class QString;
class QJsonObject;
QT_END_NAMESPACE

namespace qtiva::agent::utils {
QString serializeProperty(const QObject *object, const QMetaProperty &metaProperty);
QString serializeProperty(const QVariant &value);
QJsonObject serializeAllProperties(const QObject *object);
} // namespace qtiva::agent::utils