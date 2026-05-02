#pragma once

#include <QPoint>
#include <QString>
#include <optional>

#include "playback/ActionOutcome.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::playback {
class GuiBridge;
} // namespace qtiva::agent::playback

namespace qtiva::agent::playback::gestures {

// Synthetic touch primitives. Use QTest::touchEvent, which routes through
// Qt's window-system interface layer - the same path real touchscreen
// events take. That makes them behave correctly on Android and on desktop
// Qt windows that opt in to touch.
//
// `localPos`:
//   -> for QWidget targets - widget-local coordinates;
//   -> for QQuickItem targets - item-local coordinates (will be mapped to
//      window-local by the resolver);
//   -> nullopt - use centre of the target.
//
// These primitives are the shared low-level layer.

ActionOutcome touchClick(GuiBridge *bridge, QObject *object, std::optional<QPoint> localPos,
                         int timeoutMs) noexcept;
ActionOutcome touchDblClick(GuiBridge *bridge, QObject *object, std::optional<QPoint> localPos,
                            int timeoutMs) noexcept;
} // namespace qtiva::agent::playback::gestures
