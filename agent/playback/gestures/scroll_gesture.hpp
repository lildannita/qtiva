#pragma once

#include <QPoint>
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
ActionOutcome dispatchInSight(GuiBridge *bridge, const LiveTarget &object,
                              std::optional<QPoint> localPos, int timeoutMs,
                              std::function<void(ActionOutcome &)> work) noexcept;
} // namespace qtiva::agent::playback::gestures
