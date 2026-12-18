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
#include "scroll_gesture.hpp"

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

// Text a keyboard delivers together with `key`. QTest::keyClick(Qt::Key)
// takes it from QTest::keyToAscii, which knows Latin-1 keys only and
// asserts (aborting the AUT) on any other key code, so the text is built
// here and passed through the QString overload of sendKeyEvent instead.
QString textForKey(int key, Qt::KeyboardModifiers mods) noexcept
{
    if (mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
        return {};
    }
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return QStringLiteral("\r");
    case Qt::Key_Tab:
        return QStringLiteral("\t");
    case Qt::Key_Backspace:
        return QStringLiteral("\b");
    case Qt::Key_Escape:
        return QStringLiteral("\x1b");
    case Qt::Key_Space:
        return QStringLiteral(" ");
    default:
        break;
    }
    // A character key shares its code with the upper-case character it
    // produces, which may lie outside the BMP; codes from 0x01000000 up
    // belong to non-character keys.
    if (key <= 0x20 || key > 0x10ffff) {
        return {};
    }
    const auto code = static_cast<uint>(key);
    if (!QChar::isPrint(code)) {
        return {};
    }
    const auto ucs4 = static_cast<uint>((mods & Qt::ShiftModifier) ? QChar::toUpper(code)
                                                                   : QChar::toLower(code));
    if (!QChar::requiresSurrogates(ucs4)) {
        return QString(QChar(static_cast<ushort>(ucs4)));
    }
    const QChar pair[] = { QChar(static_cast<ushort>(QChar::highSurrogate(ucs4))),
                           QChar(static_cast<ushort>(QChar::lowSurrogate(ucs4))) };
    return QString(pair, 2);
}

void deliverKeyClick(const qtiva::agent::playback::gestures::ResolvedKbdTarget &t, int key,
                     Qt::KeyboardModifiers mods) noexcept
{
    const auto text = textForKey(key, mods);
    if (t.isWidgetValid()) {
        QTest::sendKeyEvent(QTest::Click, t.widget.data(), static_cast<Qt::Key>(key), text, mods,
                            -1);
    }
    else if (t.isWindowValid()) {
        QTest::sendKeyEvent(QTest::Click, t.window.data(), static_cast<Qt::Key>(key), text, mods,
                            -1);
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
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        // A line break or a tab in the text is a key a person presses (Enter,
        // Tab). Sent as a bare character, a line break is dropped by Qt's
        // text controls: they insert printable characters only.
        if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) {
            // "\r\n" is a single line break
            if (ch == QLatin1Char('\r') && i + 1 < text.size()
                && text.at(i + 1) == QLatin1Char('\n')) {
                ++i;
            }
            deliverKeyClick(t, Qt::Key_Return, Qt::NoModifier);
            continue;
        }
        if (ch == QLatin1Char('\t')) {
            deliverKeyClick(t, Qt::Key_Tab, Qt::NoModifier);
            continue;
        }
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
ActionOutcome keyClick(GuiBridge *bridge, const LiveTarget &object, int key,
                       Qt::KeyboardModifiers modifiers, int timeoutMs) noexcept
{
    return dispatchInSight(bridge, object, std::nullopt, timeoutMs,
                           [object, key, modifiers](ActionOutcome &inner) {
                               auto resolution = resolveKbdTarget(object.get());
                               if (!resolution.ok()) {
                                   inner.fromResolution(std::move(resolution));
                                   return;
                               }
                               ensureFocus(resolution.target);
                               deliverKeyClick(resolution.target, key, modifiers);
                           });
}

ActionOutcome typeText(GuiBridge *bridge, const LiveTarget &object, const QString &text,
                       int timeoutMs) noexcept
{
    return dispatchInSight(bridge, object, std::nullopt, timeoutMs,
                           [object, text](ActionOutcome &inner) {
                               auto resolution = resolveKbdTarget(object.get());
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
