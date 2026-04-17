#pragma once

#include <QEvent>
#include <QKeySequence>
#include <QLatin1String>
#include <QMetaObject>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QQuickItem>
#include <QString>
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

QT_BEGIN_NAMESPACE
class QItemSelectionModel;
QT_END_NAMESPACE

namespace qtiva::agent::record::utils {

// ============================================================================
// Qt5/Qt6 compatibility helpers for event positions
// ============================================================================

inline QPointF mouseGlobalPosF(const QMouseEvent *e) noexcept
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->globalPosition();
#else
    return QPointF(e->globalPos());
#endif
}

inline QPoint mouseGlobalPos(const QMouseEvent *e) noexcept
{
    return mouseGlobalPosF(e).toPoint();
}

inline QPointF mouseLocalPosF(const QMouseEvent *e) noexcept
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position();
#else
    return e->localPos();
#endif
}

inline QPoint mouseLocalPos(const QMouseEvent *e) noexcept
{
    return mouseLocalPosF(e).toPoint();
}

inline QPointF firstTouchGlobalPosF(const QTouchEvent *e) noexcept
{
    if (e == nullptr) {
        return {};
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const auto &points = e->points();
    return points.isEmpty() ? QPointF{} : points.first().globalPosition();
#else
    const auto &points = e->touchPoints();
    return points.isEmpty() ? QPointF{} : points.first().screenPos();
#endif
}

inline QPoint firstTouchGlobalPos(const QTouchEvent *e) noexcept
{
    return firstTouchGlobalPosF(e).toPoint();
}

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

inline bool metaObjectWatcher(const QMetaObject *meta, QLatin1String className) noexcept
{
    while (meta != nullptr) {
        if (className == meta->className()) {
            return true;
        }
        meta = meta->superClass();
    }
    return false;
}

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
        if (metaObjectWatcher(component->metaObject(), desc.first)) {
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
        d = d->parent();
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
    const auto pos = component->mapFromGlobal(mouseGlobalPos(event));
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

QString escapeText(const QString &text) noexcept;

QString mouseButtonToString(Qt::MouseButton button) noexcept;
std::optional<Qt::MouseButton> mouseButtonFromString(const QString &s) noexcept;

std::optional<record::ChangeType> changeTypeFromString(const QString &s) noexcept;

inline QString keyToString(int key) noexcept
{
    return QKeySequence(static_cast<Qt::Key>(key)).toString();
}

// ============================================================================
// Item-view helpers (Widgets only)
// ============================================================================

QString treeIndexPath(const QModelIndex &index) noexcept;
QString selectedCellsData(const QItemSelectionModel *selectionModel) noexcept;
} // namespace qtiva::agent::record::utils
