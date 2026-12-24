#pragma once

#include <QPoint>
#include <QRectF>
#include <functional>
#include <optional>

#include "playback/ActionOutcome.hpp"
#include "playback/LiveTarget.hpp"

namespace qtiva::agent::playback {
class GuiBridge;
} // namespace qtiva::agent::playback

namespace qtiva::agent::playback::gestures {
/// Playback thread. Scrolls `object`, or the point `localPos` in it, into sight in the scroll
/// areas around it as a person does: with the wheel, by dragging a finger on Android.
ActionOutcome scrollIntoSight(GuiBridge *bridge, const LiveTarget &object,
                              std::optional<QPoint> localPos, int timeoutMs) noexcept;
/// `findPos`, if given, finds `localPos` anew on the GUI thread before every attempt: a delegate
/// may move after the view has been scrolled to it.
ActionOutcome
dispatchInSight(GuiBridge *bridge, const LiveTarget &object, std::optional<QPoint> localPos,
                int timeoutMs, std::function<void(ActionOutcome &)> work,
                std::function<std::optional<QPoint>(ActionOutcome &)> findPos = {}) noexcept;
/// GUI thread. The part of the window where `object` can be seen, in window coordinates: the
/// window and the ancestors that clip (scroll areas among them) cut it.
QRectF sightRect(QObject *object) noexcept;
} // namespace qtiva::agent::playback::gestures
