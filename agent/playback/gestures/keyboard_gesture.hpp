#pragma once

#include <QObject>
#include <QString>
#include "playback/ActionOutcome.hpp"
#include "playback/LiveTarget.hpp"

namespace qtiva::agent::playback {
class GuiBridge;
} // namespace qtiva::agent::playback

namespace qtiva::agent::playback::gestures {

// Core keyboard primitives.
//
// Higher-level handlers (setText, typeText, keyEvent) compose these to
// build full user-like sequences (e.g. setText = SelectAll-shortcut +
// Delete + typeText).
//
// `object` is a LiveTarget because the gesture itself runs later, on the GUI
// thread: a target destroyed in between is reported as ObjectNotFound.

/// Single key press+release on the target with the given modifiers.
ActionOutcome keyClick(GuiBridge *bridge, const LiveTarget &object, int key,
                       Qt::KeyboardModifiers modifiers, int timeoutMs) noexcept;

/// Types each character of `text` into the target as if from the keyboard.
/// Empty text is a successful no-op.
ActionOutcome typeText(GuiBridge *bridge, const LiveTarget &object, const QString &text,
                       int timeoutMs) noexcept;
} // namespace qtiva::agent::playback::gestures
