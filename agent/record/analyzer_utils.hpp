#pragma once

#include <QEvent>
#include <QJsonArray>
#include <QKeySequence>
#include <QLatin1String>
#include <QMetaObject>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QQuickItem>
#include <QString>
#include <QStringList>
#include <QTouchEvent>
#include <QVariant>
#include <QWidget>
#include <Qt>
#include <QtGlobal>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "RecordTypes.hpp"
#include "utils/qt_compat.hpp"
#include "common/change_type.hpp"

QT_BEGIN_NAMESPACE
class QAbstractItemView;
QT_END_NAMESPACE

namespace qtiva::agent::record::utils {

// ============================================================================
// Mouse event validity + cloning
// ============================================================================

template <typename GuiComponent>
bool mouseEventCanBeFiltered(const GuiComponent *component, const QMouseEvent *event,
                             bool shouldBePressEvent = false) noexcept
{
    QTIVA_CHECK_GUI_CLASS(GuiComponent);
    if (component == nullptr || event == nullptr || event->button() != Qt::LeftButton) {
        return false;
    }
    const auto t = event->type();
    const auto wanted = shouldBePressEvent ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease;
    return t == wanted || t == QEvent::MouseButtonDblClick;
}

inline std::unique_ptr<QMouseEvent> cloneMouseEvent(const QEvent *event) noexcept
{
    auto *me = static_cast<const QMouseEvent *>(event);
    if (me == nullptr) {
        return nullptr;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return std::make_unique<QMouseEvent>(me->type(), me->position(), me->scenePosition(),
                                         me->globalPosition(), me->button(), me->buttons(),
                                         me->modifiers(), me->pointingDevice());
#else
    return std::make_unique<QMouseEvent>(me->type(), me->localPos(), me->windowPos(),
                                         me->screenPos(), me->button(), me->buttons(),
                                         me->modifiers());
#endif
}

// ============================================================================
// Component lookup: walk the parent chain up to `depth`, return when a class
// that matches `className` is found.
// ============================================================================

template <typename GuiComponent>
std::pair<const GuiComponent *, size_t>
searchSpecificComponentWithIteration(const GuiComponent *component,
                                     const std::pair<QLatin1String, size_t> &desc) noexcept
{
    QTIVA_CHECK_GUI_CLASS(GuiComponent);

    std::function<const GuiComponent *(const GuiComponent *)> parentGetter;
    if constexpr (std::is_same_v<GuiComponent, QWidget>) {
        parentGetter = [](const GuiComponent *c) { return c->parentWidget(); };
    }
    else {
        // parentItem() sometimes returns odd parents in QtQuick; the QObject
        // parent chain is more reliable in practice
        parentGetter
            = [](const GuiComponent *c) { return qobject_cast<const QQuickItem *>(c->parent()); };
    }

    for (size_t i = 1; i <= desc.second && component != nullptr; ++i) {
        if (agent::utils::metaObjectInherits(component->metaObject(), desc.first)) {
            return { component, i };
        }
        component = parentGetter(component);
    }
    return { nullptr, 0 };
}

template <typename GuiComponent>
const GuiComponent *searchSpecificComponent(const GuiComponent *component,
                                            const std::pair<QLatin1String, size_t> &desc) noexcept
{
    return searchSpecificComponentWithIteration(component, desc).first;
}

// ============================================================================
// Signal/slot connection helpers
// ============================================================================

template <typename Target, typename GuiComponent, typename Signal, typename Slot>
QMetaObject::Connection connectIfType(const GuiComponent *sender, Signal signal,
                                      const QObject *receiver, Slot slot) noexcept
{
    QTIVA_CHECK_GUI_CLASS(GuiComponent);
    if (sender == nullptr || receiver == nullptr) {
        return {};
    }
    if (auto *cast = qobject_cast<const Target *>(sender)) {
        return QObject::connect(cast, signal, receiver, slot);
    }
    return {};
}

template <typename Sender, typename Signal, typename Slot>
QMetaObject::Connection connectObject(const Sender *sender, Signal signal, const QObject *receiver,
                                      Slot slot) noexcept
{
    if (sender == nullptr || receiver == nullptr) {
        return {};
    }
    return QObject::connect(sender, signal, receiver, slot);
}

inline bool connectionsAreLive(const std::vector<QMetaObject::Connection> &cs) noexcept
{
    for (const auto &c : cs) {
        if (c) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// Object tree walking / geometry
// ============================================================================

template <typename GuiComponent>
bool isObjectAncestor(const GuiComponent *ancestor, const GuiComponent *descendant) noexcept
{
    QTIVA_CHECK_GUI_CLASS(GuiComponent);
    if (ancestor == nullptr || descendant == nullptr) {
        return false;
    }
    auto *a = qobject_cast<const QObject *>(ancestor);
    auto *d = qobject_cast<const QObject *>(descendant);
    while (d != nullptr) {
        if (d == a) {
            return true;
        }
        // A QML delegate has only a parent item
        const auto *parent = d->parent();
        if (parent == nullptr) {
            if (const auto *item = qobject_cast<const QQuickItem *>(d)) {
                parent = item->parentItem();
            }
        }
        d = parent;
    }
    return false;
}

enum class ClickInformation {
    None,
    ClickInsideComponent,
    ClickOutsideComponent,
    ClickOnAnotherComponent,
};

template <typename GuiComponent>
ClickInformation getClickInformation(const GuiComponent *component, const QMouseEvent *event,
                                     const std::pair<QLatin1String, size_t> &desc) noexcept
{
    QTIVA_CHECK_GUI_CLASS(GuiComponent);
    if (!mouseEventCanBeFiltered(component, event)) {
        return ClickInformation::None;
    }
    component = searchSpecificComponent(component, desc);
    if (component == nullptr) {
        return ClickInformation::ClickOnAnotherComponent;
    }
    const auto rect = component->boundingRect();
    const auto pos = component->mapFromGlobal(agent::utils::mouseGlobalPos(event));
    return rect.contains(pos) ? ClickInformation::ClickInsideComponent
                              : ClickInformation::ClickOutsideComponent;
}

// ============================================================================
// QVariant typed unpacking
// ============================================================================

template <typename T> T fromVariant(const QVariant &v) noexcept
{
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, double> || std::is_same_v<T, bool>
                      || std::is_same_v<T, QString>,
                  "Unsupported type");
    if constexpr (std::is_same_v<T, int>)
        return v.toInt();
    else if constexpr (std::is_same_v<T, double>)
        return v.toDouble();
    else if constexpr (std::is_same_v<T, bool>)
        return v.toBool();
    else
        return v.toString();
}

// ============================================================================
// Text helpers
// ============================================================================

QString mouseButtonToString(Qt::MouseButton button) noexcept;
std::optional<Qt::MouseButton> mouseButtonFromString(const QString &s) noexcept;

QString changeTypeToString(common::ChangeType) noexcept;
std::optional<common::ChangeType> changeTypeFromString(const QString &s) noexcept;

/// A bare modifier or lock key: it neither types a character nor is
/// recorded as a key of its own.
inline bool isModifierOrLockKey(int key) noexcept
{
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Meta:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
        return true;
    default:
        return false;
    }
}

/// Portable key sequence ("Return", "Ctrl+S", "Shift+A") for a key press.
/// Empty for presses that carry no key of their own (bare modifiers and
/// lock keys, unknown keys) and for keys Qt has no name for - those are
/// not recorded.
inline QString keyToString(int key, Qt::KeyboardModifiers modifiers) noexcept
{
    if (key == 0 || key == Qt::Key_unknown || isModifierOrLockKey(key)) {
        return {};
    }
    const Qt::KeyboardModifiers recorded
        = Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
    const auto sequence = QKeySequence(key | static_cast<int>(modifiers & recorded))
                              .toString(QKeySequence::PortableText);
    // Qt names only some non-character keys. For the rest (dead keys, Super,
    // Compose, input method keys) toString() falls back to the key code cut
    // to 16 bits: a random character that would play back as another key.
    if (key >= Qt::Key_Escape) {
        const auto parsed = QKeySequence::fromString(sequence, QKeySequence::PortableText);
        if (parsed.isEmpty() || (static_cast<int>(parsed[0]) & ~Qt::KeyboardModifierMask) != key) {
            return {};
        }
    }
    return sequence;
}

/// The chords of a key sequence as keyToString() writes them, one per
/// keyEvent(), which plays a single chord. Chords Qt has no name for are
/// left out.
inline QStringList keySequenceChords(const QKeySequence &sequence) noexcept
{
    QStringList chords;
    for (int i = 0; i < sequence.count(); ++i) {
        const int chord = static_cast<int>(sequence[i]);
        const auto key
            = keyToString(chord & ~Qt::KeyboardModifierMask,
                          static_cast<Qt::KeyboardModifiers>(chord & Qt::KeyboardModifierMask));
        if (!key.isEmpty()) {
            chords.push_back(key);
        }
    }
    return chords;
}

/// Portable names of the modifiers held during a mouse action ("Ctrl+Shift"),
/// in the order keyToString() writes them. Empty when none is held.
inline QString modifiersToString(Qt::KeyboardModifiers modifiers) noexcept
{
    QStringList names;
    if (modifiers & Qt::MetaModifier) {
        names.push_back(QStringLiteral("Meta"));
    }
    if (modifiers & Qt::ControlModifier) {
        names.push_back(QStringLiteral("Ctrl"));
    }
    if (modifiers & Qt::AltModifier) {
        names.push_back(QStringLiteral("Alt"));
    }
    if (modifiers & Qt::ShiftModifier) {
        names.push_back(QStringLiteral("Shift"));
    }
    return names.join(QLatin1Char('+'));
}

// ============================================================================
// Item-view helpers (Widgets only)
// ============================================================================

/// Rows from `root` (the view's root index) down to `index`
QJsonArray treeIndexPath(const QModelIndex &index, const QModelIndex &root) noexcept;
ViewPosition viewPosition(const QAbstractItemView *view, const QModelIndex &index) noexcept;
/// The selection of `view` as a script gives it to setSelection(): rectangles
/// of cells, each within one parent, sorted as in the model. Empty when
/// nothing is selected.
QJsonArray selectedCellRanges(const QAbstractItemView *view) noexcept;
} // namespace qtiva::agent::record::utils
