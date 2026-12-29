#include "TextHandlers.hpp"

#include <QAbstractItemView>
#include <QDateTimeEdit>
#include <QKeySequence>
#include <QLatin1String>
#include <QObject>
#include <QQuickItem>
#include <QStringLiteral>

#include <memory>
#include <optional>

#include "class_check.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/keyboard_gesture.hpp"
#include "view_cell.hpp"

namespace {
using namespace qtiva::agent::playback::handlers;

// A combo box and a QML spin box take text only when they are editable; a
// widget spin box takes the keys into its field itself
constexpr ClassList kTextEditClasses = {
    "QLineEdit",       "QTextEdit",      "QPlainTextEdit", "QAbstractSpinBox", "QComboBox",
    "QQuickTextInput", "QQuickTextEdit", "QQuickComboBox", "QQuickSpinBox",
};

// The views a cell position addresses, as for delegateClick()
constexpr ClassList kItemViewClasses = {
    "QAbstractItemView",
    "QQuickItemView",
    "QQuickTableView",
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

// The readiness of a command whose request has a cell position: the target
// is an item view, a widget or a QML one, and the editor of that cell is open
bool cellEditorReady(const qtiva::agent::playback::handlers::ActionContext &ctx,
                     qtiva::agent::playback::ActionOutcome &outcome) noexcept
{
    using namespace qtiva::agent::playback::handlers;
    // Called on the dispatcher's GUI step right after it set the target
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    const auto request = readViewCellRequest(ctx.params);
    Q_ASSERT_X(request.position.has_value(), "cellEditorReady", "a request without a cell");
    if (!requireClass(target, kItemViewClasses, outcome)) {
        return false;
    }
    // A cell or an editor that is not there yet leaves only a diagnostic:
    // the dispatcher keeps waiting and reports it on timeout
    if (const auto *view = qobject_cast<const QAbstractItemView *>(target)) {
        return findWidgetCellEditor(view, request, outcome) != nullptr;
    }
    const auto *view = qobject_cast<const QQuickItem *>(target);
    Q_ASSERT_X(view != nullptr, "cellEditorReady", "an item view class that is not a QQuickItem");
    return findQuickCellEditor(view, request, outcome) != nullptr;
}

// The object the keys of a command go to: the target or the field inside an
// editable QML ComboBox or SpinBox, or with a cell position the editor open
// on that cell, scrolled into sight first. Empty, with an error in
// `outcome`, when the target or the editor has gone since the readiness
// check.
std::optional<qtiva::agent::playback::LiveTarget>
keysTarget(const qtiva::agent::playback::handlers::ActionContext &ctx,
           qtiva::agent::playback::ActionOutcome &outcome) noexcept
{
    using namespace qtiva::agent::playback;
    using namespace qtiva::agent::playback::handlers;
    const auto request = readViewCellRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    // Shared: the GUI step may outlive this call when it times out
    auto editor = std::make_shared<std::optional<LiveTarget>>();
    outcome = ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, request, editor](ActionOutcome &inner) {
            auto *target = liveTarget.get();
            if (target == nullptr) {
                inner.setTargetGone();
                return;
            }
            if (!request.position.has_value()) {
                // An editable QML ComboBox or SpinBox leaves the keys to the
                // field inside it, where a person types: sent to the control,
                // they would not reach the field
                const auto isQuickEditable
                    = (target->inherits("QQuickComboBox") || target->inherits("QQuickSpinBox"))
                      && target->property("editable").toBool();
                auto *field = isQuickEditable
                                  ? target->property("contentItem").value<QQuickItem *>()
                                  : nullptr;
                editor->emplace(field != nullptr ? field : target);
                return;
            }
            // Keys reach an editor scrolled out of sight too, but a person
            // sees the field they type in
            QObject *found = nullptr;
            if (auto *view = qobject_cast<QAbstractItemView *>(target)) {
                found = findWidgetCellEditor(view, request, inner);
                if (found != nullptr && !showWidgetCell(view, request, inner).has_value()) {
                    return;
                }
            }
            else {
                // cellEditorReady() has checked the class
                auto *quickView = qobject_cast<QQuickItem *>(target);
                Q_ASSERT_X(quickView != nullptr, "keysTarget",
                           "an item view class that is not a QQuickItem");
                if (quickView == nullptr) {
                    inner.errorCode = qtiva::ipc::playback::Error::InternalError;
                    inner.diagnostic
                        = QStringLiteral("the target is neither a widget nor a QML view");
                    return;
                }
                // A QML view may rebuild its delegates as it scrolls: the
                // editor is looked up after the scroll
                if (!showQuickCell(quickView, request, inner).has_value()) {
                    return;
                }
                found = findQuickCellEditor(quickView, request, inner);
            }
            if (found == nullptr) {
                if (inner.ok()) {
                    inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                }
                return;
            }
            editor->emplace(found);
        });
    if (!outcome.ok()) {
        return std::nullopt;
    }
    Q_ASSERT_X(editor->has_value(), "keysTarget", "the GUI step found no receiver yet succeeded");
    if (!editor->has_value()) {
        outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
        outcome.diagnostic = QStringLiteral("the receiver of the keys was not found");
    }
    return *editor;
}

// The text is read in the field's display format and set as its date, time or both
void setDateTimeText(QDateTimeEdit *edit, const QString &text,
                     qtiva::agent::playback::ActionOutcome &outcome) noexcept
{
    const auto format = edit->displayFormat();
    const auto value = edit->locale().toDateTime(text, format);
    if (!value.isValid()) {
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic
            = QStringLiteral("'%1' does not match the field format '%2'").arg(text, format);
        return;
    }
    const auto sections = edit->displayedSections();
    if (!(sections & QDateTimeEdit::DateSections_Mask)) {
        edit->setTime(value.time());
    }
    else if (!(sections & QDateTimeEdit::TimeSections_Mask)) {
        edit->setDate(value.date());
    }
    else {
        edit->setDateTime(value);
    }
}

// A cell position makes the target an item view: the text goes to the
// editor open on that cell
bool textTargetReady(const qtiva::agent::playback::handlers::ActionContext &ctx,
                     qtiva::agent::playback::ActionOutcome &outcome) noexcept
{
    using namespace qtiva::agent::playback::handlers;
    if (!readViewCellRequest(ctx.params).position.has_value()) {
        // Called on the dispatcher's GUI step right after it set the target
        auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
        if (!requireClass(target, kTextEditClasses, outcome)) {
            return false;
        }
        const auto isCombo = target->inherits("QComboBox") || target->inherits("QQuickComboBox");
        const auto mayBeReadOnly = isCombo || target->inherits("QQuickSpinBox");
        if (mayBeReadOnly && !target->property("editable").toBool()) {
            outcome.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
            outcome.objectClass = QString::fromUtf8(target->metaObject()->className());
            outcome.diagnostic
                = isCombo ? QStringLiteral(
                                "the combo box is not editable: choose an item with selectItem()")
                          : QStringLiteral("the spin box is not editable");
            return false;
        }
        return true;
    }
    return cellEditorReady(ctx, outcome);
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// SetTextHandler
// ---------------------------------------------------------------------------

bool SetTextHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    return textTargetReady(ctx, *outcome);
}

ActionOutcome SetTextHandler::perform(const ActionContext &ctx) noexcept
{
    const auto text = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kText)).toString();
    const auto selectAll = platformSelectAllChord();

    // Only the text is replaced: a cell editor stays open until the keys
    // that close it, which the script gives as a person pressed them
    ActionOutcome gr;
    const auto keys = keysTarget(ctx, gr);
    if (!keys.has_value()) {
        return gr;
    }

    // TODO: type a date/time field as a person does. Select All and typing change nothing
    // there. Home (Cmd+Left on macOS) or entering the field by Tab selects the first
    // section; typed digits fill a section and move on to the next one by themselves;
    // a typed separator skips one more section, so only digits are typed. Sections that
    // are not full after their digits (formats "h", "d", "M") and month names need more.
    const auto keysReceiver = *keys;
    auto isDateTime = std::make_shared<bool>(false);
    gr = ActionOutcome::dispatch(ctx.guiBridge, ctx.remainingMs(),
                                 [keysReceiver, text, isDateTime](ActionOutcome &inner) {
                                     auto *receiver = keysReceiver.get();
                                     if (receiver == nullptr) {
                                         inner.setTargetGone();
                                         return;
                                     }
                                     auto *edit = qobject_cast<QDateTimeEdit *>(receiver);
                                     if (edit == nullptr) {
                                         return;
                                     }
                                     *isDateTime = true;
                                     setDateTimeText(edit, text, inner);
                                 });
    if (!gr.ok() || *isDateTime) {
        return gr;
    }

    gr = gestures::keyClick(ctx.guiBridge, *keys, selectAll.key, selectAll.modifiers,
                            ctx.remainingMs());
    if (!gr.ok()) {
        return gr;
    }
    gr = gestures::keyClick(ctx.guiBridge, *keys, Qt::Key_Delete, Qt::NoModifier,
                            ctx.remainingMs());
    if (!gr.ok()) {
        return gr;
    }
    // Empty text skips the type step inside the gesture, so an empty
    // setText() call is a valid "clear the field" operation
    return gestures::typeText(ctx.guiBridge, *keys, text, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// TypeTextHandler
// ---------------------------------------------------------------------------

bool TypeTextHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    return textTargetReady(ctx, *outcome);
}

ActionOutcome TypeTextHandler::perform(const ActionContext &ctx) noexcept
{
    const auto text = ctx.params.value(QLatin1String(qtiva::ipc::playback::key::kText)).toString();
    // A view selects the whole text when it opens an editor: typed right
    // after that, the text replaces it, as it would for a person
    ActionOutcome gr;
    const auto keys = keysTarget(ctx, gr);
    if (!keys.has_value()) {
        return gr;
    }
    return gestures::typeText(ctx.guiBridge, *keys, text, ctx.remainingMs());
}

// ---------------------------------------------------------------------------
// KeyEventHandler
// ---------------------------------------------------------------------------

bool KeyEventHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    // A key goes to any object; with a cell position, to the editor of a cell
    if (!readViewCellRequest(ctx.params).position.has_value()) {
        return true;
    }
    return cellEditorReady(ctx, *outcome);
}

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

    ActionOutcome outcome;
    const auto keys = keysTarget(ctx, outcome);
    if (!keys.has_value()) {
        return outcome;
    }
    return gestures::keyClick(ctx.guiBridge, *keys, key, mods, ctx.remainingMs());
}
} // namespace qtiva::agent::playback::handlers
