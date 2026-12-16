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
//
// `object` is a LiveTarget because the gesture itself runs later, on the GUI
// thread: a target destroyed in between is reported as ObjectNotFound.

ActionOutcome touchClick(GuiBridge *bridge, const LiveTarget &object,
                         std::optional<QPoint> localPos, int timeoutMs) noexcept;
ActionOutcome touchDblClick(GuiBridge *bridge, const LiveTarget &object,
                            std::optional<QPoint> localPos, int timeoutMs) noexcept;
// Touch, hold for `holdMs`, lift: a long press. `timeoutMs` covers the hold.
ActionOutcome touchHold(GuiBridge *bridge, const LiveTarget &object, std::optional<QPoint> localPos,
                        int holdMs, int timeoutMs) noexcept;
} // namespace qtiva::agent::playback::gestures
