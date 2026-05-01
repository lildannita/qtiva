#include "TextHandlers.hpp"

#include <QKeySequence>
#include <QLatin1String>
#include <QObject>

#include "class_check.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/keyboard_gesture.hpp"

namespace {
constexpr auto kTextEditClasses = {
    "QLineEdit", "QTextEdit", "QPlainTextEdit", "QQuickTextInput", "QQuickTextEdit",
};

struct DecomposedChord {
    int key = Qt::Key_A;
    Qt::KeyboardModifiers modifiers = Qt::ControlModifier;
};

// Pulls the platform-canonical "Select All" shortcut from QKeySequence and
// decomposes it into a (key, modifiers) pair. On macOS this resolves to
// Cmd+A regardless of whether the AUT opts out of the Ctrl/Meta swap, on
// other platforms to Ctrl+A. The fallback is the historic Ctrl+A in case
// of an embedded Qt build without StandardKey bindings.
DecomposedChord platformSelectAllChord() noexcept
{
    const auto seq = QKeySequence(QKeySequence::SelectAll);
    if (seq.isEmpty()) {
        return {}; // fallback: Ctrl+A
    }
    // Cross-Qt5/Qt6 decomposition: Qt5 -> seq[0] is int; Qt6 -> QKeyCombination.
    // static_cast through int for both.
    const int chord = static_cast<int>(seq[0]);
    DecomposedChord out;
    out.key = chord & ~Qt::KeyboardModifierMask;
    out.modifiers = static_cast<Qt::KeyboardModifiers>(chord & Qt::KeyboardModifierMask);
    return out;
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// SetTextHandler
// ---------------------------------------------------------------------------

bool SetTextHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kTextEditClasses, *outcome);
}

ActionOutcome SetTextHandler::perform(const ActionContext &ctx) noexcept
{
    const auto text = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kText)).toString();
    const auto selectAll = platformSelectAllChord();

    auto gr = gestures::keyClick(ctx.guiBridge, ctx.target, selectAll.key, selectAll.modifiers,
                                 ctx.guiTimeoutMs);
    if (!gr.ok()) {
        return ActionOutcome(std::move(gr));
    }
    gr = gestures::keyClick(ctx.guiBridge, ctx.target, Qt::Key_Delete, Qt::NoModifier,
                            ctx.guiTimeoutMs);
    if (!gr.ok()) {
        return ActionOutcome(std::move(gr));
    }
    // Empty text skips the type step inside the gesture, so an empty
    // setText() call is a valid "clear the field" operation
    return ActionOutcome(gestures::typeText(ctx.guiBridge, ctx.target, text, ctx.guiTimeoutMs));
}

// ---------------------------------------------------------------------------
// TypeTextHandler
// ---------------------------------------------------------------------------

bool TypeTextHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    return requireClass(target, kTextEditClasses, *outcome);
}

ActionOutcome TypeTextHandler::perform(const ActionContext &ctx) noexcept
{
    const auto text = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kText)).toString();
    return ActionOutcome(gestures::typeText(ctx.guiBridge, ctx.target, text, ctx.guiTimeoutMs));
}
} // namespace qtiva::agent::playback::handlers
