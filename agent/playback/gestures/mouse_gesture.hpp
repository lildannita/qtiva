#pragma once

#include <QObject>
#include <QPoint>
#include <QString>
#include <optional>

#include "playback/ActionOutcome.hpp"
#include "playback/LiveTarget.hpp"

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
//
// `object` is a LiveTarget because the gesture itself runs later, on the GUI
// thread: a target destroyed in between is reported as ObjectNotFound.

ActionOutcome mouseClick(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                         Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos,
                         int timeoutMs) noexcept;
ActionOutcome mouseDblClick(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                            Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos,
                            int timeoutMs) noexcept;
// Press on target, release outside it (used by buttonPress/mouseAreaPress - Qt cancels the click if
// release lands outside the pressed widget's hit-area).
ActionOutcome mousePressReleaseOutside(GuiBridge *bridge, const LiveTarget &object,
                                       Qt::MouseButton button, Qt::KeyboardModifiers modifiers,
                                       std::optional<QPoint> localPos, int timeoutMs) noexcept;
// Press on target, hold for `holdMs`, release on it: press-and-hold. `timeoutMs` covers the hold.
ActionOutcome mouseHold(GuiBridge *bridge, const LiveTarget &object, Qt::MouseButton button,
                        Qt::KeyboardModifiers modifiers, std::optional<QPoint> localPos, int holdMs,
                        int timeoutMs) noexcept;

/// GUI thread only: the click of mouseClick() / mouseDblClick() made right
/// away, for a handler that finds the point to click in the same GUI step.
void mouseClickNow(QObject *object, Qt::MouseButton button, Qt::KeyboardModifiers modifiers,
                   std::optional<QPoint> localPos, bool isDouble, ActionOutcome &inner) noexcept;

ActionOutcome wheelEvent(GuiBridge *bridge, const LiveTarget &object, QPoint pixelDelta,
                         QPoint angleDelta, Qt::KeyboardModifiers modifiers,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept;
} // namespace qtiva::agent::playback::gestures
