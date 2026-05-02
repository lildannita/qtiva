#pragma once

#include <QVariant>
#include "playback/gestures/gesture_result.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::playback::handlers {
/// Write to a QtQuick element's property via QQmlProperty
void writeQuickProperty(QObject *target, const char *prop, const QVariant &value,
                        gestures::Inner &inner) noexcept;
} // namespace qtiva::agent::playback::handlers
