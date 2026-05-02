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

// Core mouse primitives.
//
// `localPos`:
//   -> for QWidget targets - widget-local coordinates;
//   -> for QQuickItem targets - item-local coordinates (will be mapped to
//      window-local by the resolver);
//   -> nullopt - use centre of the target.
//
// These primitives are the shared low-level layer. Higher-level handlers
// (buttonClick, buttonDblClick, mouseAreaClick, ...) are thin wrappers
// that add class checks then delegate here.

ActionOutcome mouseClick(GuiBridge *bridge, QObject *object, Qt::MouseButton button,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept;
ActionOutcome mouseDblClick(GuiBridge *bridge, QObject *object, Qt::MouseButton button,
                            std::optional<QPoint> localPos, int timeoutMs) noexcept;
// Press on target, release outside it (used by buttonPress/mouseAreaPress - Qt cancels the click if
// release lands outside the pressed widget's hit-area).
ActionOutcome mousePressReleaseOutside(GuiBridge *bridge, QObject *object, Qt::MouseButton button,
                                       std::optional<QPoint> localPos, int timeoutMs) noexcept;

ActionOutcome wheelEvent(GuiBridge *bridge, QObject *object, QPoint pixelDelta, QPoint angleDelta,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept;
} // namespace qtiva::agent::playback::gestures
