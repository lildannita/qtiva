#include "keyboard_gesture.hpp"

#include <QChar>
#include <QObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QWidget>
#include <QWindow>
#include <QtTest/QTest>

#include "gesture_target.hpp"

namespace {
void ensureFocus(const qtiva::agent::playback::gestures::ResolvedKbdTarget &t) noexcept
{
    // Idempotent: if the widget/item already has focus, this is a no-op.
    // If something else has it, we steal - which mirrors the user-like
    // behaviour of clicking into the field before typing.
    if (t.isWidgetValid()) {
        if (!t.widget->hasFocus()) {
            t.widget->setFocus(Qt::OtherFocusReason);
        }
    }
    else if (t.isWindowValid() && !t.quickItem.isNull()) {
        if (!t.quickItem->hasActiveFocus()) {
            t.quickItem->forceActiveFocus();
        }
    }
}

void deliverKeyClick(const qtiva::agent::playback::gestures::ResolvedKbdTarget &t, int key,
                     Qt::KeyboardModifiers mods) noexcept
{
    if (t.isWidgetValid()) {
        QTest::keyClick(t.widget.data(), static_cast<Qt::Key>(key), mods, -1);
    }
    else if (t.isWindowValid()) {
        QTest::keyClick(t.window.data(), static_cast<Qt::Key>(key), mods, -1);
    }
}

// Per-character delivery using the QString-text overload of sendKeyEvent.
// This bypasses QTest::keyClicks (which truncates to Latin1 via
// .toLatin1()) and lets us send the full Unicode range. For ASCII
// printable chars we still fill in the canonical Qt::Key code so widgets
// that listen for specific keys (validators, single-letter shortcuts)
// see the expected value; for everything else we send Qt::Key_unknown
// alongside the text - mirroring how IME-driven input arrives on a
// real keyboard. We do NOT auto-add Qt::ShiftModifier for uppercase
// letters - this matches QTest::keyClicks semantics, where the text
// field is the source of truth and modifiers are user-controlled.
void deliverKeyClicks(const qtiva::agent::playback::gestures::ResolvedKbdTarget &t,
                      const QString &text) noexcept
{
    for (const QChar ch : text) {
        const auto unicode = ch.unicode();
        const auto isAsciiPrintable = unicode >= 0x20 && unicode < 0x7F;
        const auto key
            = isAsciiPrintable ? static_cast<Qt::Key>(ch.toUpper().unicode()) : Qt::Key_unknown;
        if (t.isWidgetValid()) {
            QTest::sendKeyEvent(QTest::Click, t.widget.data(), key, QString(ch), Qt::NoModifier,
                                -1);
        }
        else if (t.isWindowValid()) {
            QTest::sendKeyEvent(QTest::Click, t.window.data(), key, QString(ch), Qt::NoModifier,
                                -1);
        }
    }
}
} // namespace

namespace qtiva::agent::playback::gestures {
ActionOutcome keyClick(GuiBridge *bridge, QObject *object, int key, Qt::KeyboardModifiers modifiers,
                       int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(bridge, timeoutMs,
                                   [object, key, modifiers](ActionOutcome &inner) {
                                       auto resolution = resolveKbdTarget(object);
                                       if (!resolution.ok()) {
                                           inner.fromResolution(std::move(resolution));
                                           return;
                                       }
                                       ensureFocus(resolution.target);
                                       deliverKeyClick(resolution.target, key, modifiers);
                                   });
}

ActionOutcome typeText(GuiBridge *bridge, QObject *object, const QString &text,
                       int timeoutMs) noexcept
{
    return ActionOutcome::dispatch(bridge, timeoutMs, [object, text](ActionOutcome &inner) {
        auto resolution = resolveKbdTarget(object);
        if (!resolution.ok()) {
            inner.fromResolution(std::move(resolution));
            return;
        }
        ensureFocus(resolution.target);
        if (text.isEmpty()) {
            return; // empty typeText is a successful no-op
        }
        deliverKeyClicks(resolution.target, text);
    });
}
} // namespace qtiva::agent::playback::gestures
