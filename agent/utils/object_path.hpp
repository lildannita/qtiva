#pragma once

#include <QObject>
#include <QString>

#include <functional>

namespace qtiva::agent::utils {
QString objectPath(const QObject *obj) noexcept;
QObject *objectByPath(const QString &path, const QObjectList &roots,
                      const std::function<bool(QObject *)> &isEligible) noexcept;
} // namespace qtiva::agent::utils
