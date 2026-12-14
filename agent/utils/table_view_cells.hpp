#pragma once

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

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
/// The TreeView of Qt Quick (6.3+): a TableView over the rows of the
/// expanded tree. The qttreeview add-on for Qt 5 has a class of the same
/// name with another API.
inline bool isQuickTreeView(const QObject *view) noexcept
{
    return view->inherits("QQuickTreeView");
}
#endif
} // namespace qtiva::agent::utils

// Qt 5 TableView has no API to map a point or a cell to a delegate. A loaded
// delegate knows its own cell, so these helpers work from the delegates the
// view has loaded. Cells are (column, row), as in QQuickTableView.
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
namespace qtiva::agent::utils {
/// The cell of the visible delegate at `contentPos`, a point in the
/// coordinates of the view's contentItem
std::optional<QPoint> tableCellAtPosition(const QQuickItem *view,
                                          const QPointF &contentPos) noexcept;

/// The visible delegate of `cell`, or null when the cell is not loaded
QQuickItem *tableItemAtCell(const QQuickItem *view, const QPoint &cell) noexcept;

/// The range of cells with a visible delegate, null when there are none
QRect loadedTableCells(const QQuickItem *view) noexcept;
} // namespace qtiva::agent::utils
#endif
