#include "KeyHandlers.hpp"

#include <QKeySequence>
#include <QLatin1String>
#include <QStringLiteral>

#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/keyboard_gesture.hpp"

namespace qtiva::agent::playback::handlers {
ActionOutcome KeyEventHandler::perform(const ActionContext &ctx) noexcept
{
    const auto keyText
        = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kKey)).toString();

    // QKeySequence::fromString understands platform-neutral notation like
    // "Ctrl+S", "Shift+F5", "Esc", "Return". The daemon already enforced
    // non-empty; the post-parse check below covers strings that look syntactic
    // but Qt rejects ("Foo+Bar"), in which case we surface a structured error
    // instead of silently sending Qt::Key_unknown.
    const auto seq = QKeySequence::fromString(keyText);
    if (seq.isEmpty()) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic = QStringLiteral("invalid key sequence: '%1'").arg(keyText);
        return outcome;
    }

    // Decompose the sequence's first chord into key + modifiers, in a way
    // that compiles against both Qt 5 (operator[] returns int) and Qt 6
    // (returns QKeyCombination). We round-trip via int for portability.
    const int chord = static_cast<int>(seq[0]);
    const int key = chord & ~Qt::KeyboardModifierMask;
    const Qt::KeyboardModifiers mods
        = static_cast<Qt::KeyboardModifiers>(chord & Qt::KeyboardModifierMask);

    return ActionOutcome(
        gestures::keyClick(ctx.guiBridge, ctx.target, key, mods, ctx.guiTimeoutMs));
}
} // namespace qtiva::agent::playback::handlers
