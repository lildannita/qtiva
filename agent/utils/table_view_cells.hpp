#pragma once

#include <QModelIndex>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QRect>

#include <optional>

QT_BEGIN_NAMESPACE
class QQuickItem;
QT_END_NAMESPACE

namespace qtiva::agent::utils {
/// A QML TableView, or a view built on it (TreeView)
inline bool isQuickTableView(const QObject *view) noexcept
{
    return view->inherits("QQuickTableView");
}

/// A QML TreeView: a TableView over the rows of the expanded tree. On Qt 6
/// it is the TreeView of Qt Quick (6.3+), on Qt 5 the qttreeview add-on, a
/// class of the same name with another API. qttreeview built for Qt 6 is
/// not supported.
inline bool isQuickTreeView(const QObject *view) noexcept
{
    return view->inherits("QQuickTreeView");
}

/// The model index a TreeView shows in `cell`, a (column, row) of the view.
/// Invalid when the view has no such cell.
QModelIndex treeIndexAtCell(const QQuickItem *view, const QPoint &cell) noexcept;

/// The (column, row) of the TreeView that shows `index`, with a row of -1
/// while a collapsed ancestor hides it
QPoint treeCellAtIndex(const QQuickItem *view, const QModelIndex &index) noexcept;

// The cells of a TableView are (column, row), as in QQuickTableView. Qt 5
// TableView has no API to map a point or a cell to a delegate; a loaded
// delegate knows its own cell, so on Qt 5 these helpers work from the
// delegates the view has loaded.

/// The cell of the visible delegate at `contentPos`, a point in the
/// coordinates of the view's contentItem
std::optional<QPoint> tableCellAtPosition(const QQuickItem *view,
                                          const QPointF &contentPos) noexcept;

/// The visible delegate of `cell`, or null when the cell is not loaded
QQuickItem *tableItemAtCell(const QQuickItem *view, const QPoint &cell) noexcept;

/// Whether the TableView has loaded its cells. It loads them at a polish,
/// after it is shown or resized.
bool hasLoadedTableCells(const QQuickItem *view) noexcept;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
/// The range of cells with a visible delegate, null when there are none
QRect loadedTableCells(const QQuickItem *view) noexcept;
#endif
} // namespace qtiva::agent::utils
