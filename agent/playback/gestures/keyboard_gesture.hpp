#pragma once

#include <QString>
#include "playback/ActionOutcome.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::playback {
class GuiBridge;
} // namespace qtiva::agent::playback

namespace qtiva::agent::playback::gestures {

// Core keyboard primitives.
//
// Higher-level handlers (setText, typeText, keyEvent) compose these to
// build full user-like sequences (e.g. setText = SelectAll-shortcut +
// Delete + typeText).

/// Single key press+release on the target with the given modifiers.
ActionOutcome keyClick(GuiBridge *bridge, QObject *object, int key, Qt::KeyboardModifiers modifiers,
                       int timeoutMs) noexcept;

/// Types each character of `text` into the target as if from the keyboard.
/// Empty text is a successful no-op.
ActionOutcome typeText(GuiBridge *bridge, QObject *object, const QString &text,
                       int timeoutMs) noexcept;
} // namespace qtiva::agent::playback::gestures
