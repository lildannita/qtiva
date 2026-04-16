#pragma once

#include <QString>

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::utils {
QString objectPath(const QObject *obj) noexcept;
} // namespace qtiva::agent::utils
