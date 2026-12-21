#pragma once

#include <QAbstractItemModel>
#include <QItemSelection>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QModelIndex>
#include <QPoint>
#include <QPointF>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

#include "playback/ActionOutcome.hpp"

QT_BEGIN_NAMESPACE
class QAbstractItemView;
class QObject;
class QQuickItem;
class QWidget;
QT_END_NAMESPACE

namespace qtiva::agent::playback::handlers {
/// An item view cell as a script addresses it: by position, by text, or by
/// both, when the position picks the cell and the text is checked against
/// it. The daemon has checked the types, findWidgetCell() and
/// checkQuickCell() check whether the position fits the view.
struct ViewCellRequest {
    /// A row (list) or an array: [row, column] (table), the rows from the
    /// root (tree)
    std::optional<QJsonValue> position;
    /// Tree column, only next to a tree path
    std::optional<int> column;
    std::optional<QString> text;
};

ViewCellRequest readViewCellRequest(const QJsonObject &params) noexcept;

/// GUI thread only. Finds the requested cell among the cells a person can
/// see in `view`: rows inside a collapsed tree node and hidden rows or
/// columns do not count, cells scrolled out of the viewport do. The text is
/// compared exactly with the cell's display data. A text alone means the
/// first such cell, row by row from the top, each row left to right.
///
/// Returns an invalid index when there is no such cell. `outcome` then
/// carries an error for a request that cannot fit the view (an array for a
/// list row, a column for a table), or only a diagnostic for a cell that is
/// not there (yet), which the caller may wait for.
QModelIndex findWidgetCell(const QAbstractItemView *view, const ViewCellRequest &request,
                           ActionOutcome &outcome) noexcept;

/// GUI thread only. The editor open on the requested cell of `view`, with
/// the split of findWidgetCell(): nullptr with only a diagnostic while the
/// cell or its editor is not there (yet). Besides an editor, a widget the
/// application set on the cell with setIndexWidget() counts.
QWidget *findWidgetCellEditor(const QAbstractItemView *view, const ViewCellRequest &request,
                              ActionOutcome &outcome) noexcept;

/// GUI thread only. Scrolls `view` so that the requested cell is in sight,
/// as a person would, and returns the point to click in viewport
/// coordinates: the centre of the part of the cell the viewport shows.
/// Meant for the action after a readiness check, so a cell that is not
/// there is an error. Empty, with an error in `outcome`, when there is no
/// such point.
std::optional<QPoint> showWidgetCell(QAbstractItemView *view, const ViewCellRequest &request,
                                     ActionOutcome &outcome) noexcept;

/// GUI thread only. Builds the selection a script gives to setSelection():
/// cell ranges, each with rows, columns (not for a list) and a parent (tree
/// only). The ranges address the model rather than the screen: rows inside a
/// collapsed tree node and hidden rows or columns count. Empty, with the
/// split of findWidgetCell() in `outcome`, when a range does not fit.
std::optional<QItemSelection> findWidgetSelection(const QAbstractItemView *view,
                                                  const QJsonArray &ranges,
                                                  ActionOutcome &outcome) noexcept;

/// GUI thread only. Checks that the requested cell is in the model of a QML
/// item view (ListView, GridView, PathView, TableView, TreeView), with the split of
/// findWidgetCell(): an error for a request that cannot fit the view, only a
/// diagnostic for a cell that is not there (yet). A QML view is addressed by
/// position only, the recorder has no text for it.
bool checkQuickCell(const QQuickItem *view, const ViewCellRequest &request,
                    ActionOutcome &outcome) noexcept;

/// GUI thread only. The QML counterpart of showWidgetCell(): scrolls `view`
/// to the requested cell and returns the point to click in view
/// coordinates, the centre of the part of the cell's delegate the view
/// shows.
std::optional<QPointF> showQuickCell(QQuickItem *view, const ViewCellRequest &request,
                                     ActionOutcome &outcome) noexcept;

/// GUI thread only. The QML counterpart of findWidgetCellEditor(): the item
/// with the active focus when it is inside the delegate of the requested
/// cell, else a visible text field inside that delegate. That is the edit
/// delegate of a TableView or TreeView, which the view puts into the
/// delegate it edits, or a field of the delegate itself.
QQuickItem *findQuickCellEditor(const QQuickItem *view, const ViewCellRequest &request,
                                ActionOutcome &outcome) noexcept;

/// A node of a QML TreeView: its column 0 index and the row of the view
/// that shows it.
struct QuickTreeNode {
    QModelIndex index;
    int row = -1;
};

/// GUI thread only. Finds the node at the requested path of a QML TreeView
/// (Qt 6, or qttreeview on Qt 5), with the split of checkQuickCell(). Nodes inside a collapsed
/// one are not there.
std::optional<QuickTreeNode> findQuickTreeNode(const QQuickItem *view,
                                               const ViewCellRequest &request,
                                               ActionOutcome &outcome) noexcept;

/// How many times the model of a QML view was replaced, and its rows were
/// changed (inserted, removed, moved, the model replaced). `count` counts the
/// changes of the number of rows the view told about: a ListView or GridView
/// tells at its layout, later than its model does. Counted by ModelWatcher.
struct ViewGenerations {
    quint64 model = 0;
    quint64 rows = 0;
    quint64 count = 0;

    bool sameRows(const ViewGenerations &other) const noexcept
    {
        return rows == other.rows && count == other.count;
    }
};
using ViewGenerationsGetter = std::function<ViewGenerations()>;

/// The row of a QML view's model that a delegate shows. An item model moves
/// `row` along with inserts, removals and moves of rows. Other models (a
/// number, a JS array) have no rows to follow: `index` is where the delegate
/// was found.
struct QuickDelegateRow {
    bool byModel = false;
    QPersistentModelIndex row;
    int index = -1;
    // The model generation at the time the delegate was found
    quint64 modelGeneration = 0;
};

enum class DelegateSearch {
    // The first match: findDelegate()
    First,
    // Every match: findDelegates()
    All,
};

/// GUI thread only. The rows, in the order of the model, of a QML ListView,
/// GridView, PathView or Repeater whose delegates' properties have the values
/// of `query`: the first one, or all of them once the model has loaded all its
/// rows. The view is scrolled to the rows it has not created, so the delegates
/// of the rows found first may be gone by the end: showQuickDelegate() gives a
/// delegate of a row. Empty while no delegate matches, with an error in
/// `outcome` when none can. A change of the rows while it scrolls ends the
/// attempt without an error.
std::vector<QuickDelegateRow> findQuickDelegates(QObject *view, const QJsonObject &query,
                                                 DelegateSearch search,
                                                 const ViewGenerationsGetter &generations,
                                                 ActionOutcome &outcome) noexcept;

/// GUI thread only. The delegate of `row` in `view`, which the view is
/// scrolled to when it has not created it, or a PathView keeps it off its
/// path. nullptr with an error when the row was removed, the view has
/// another model now or shows no delegate for the row.
QQuickItem *showQuickDelegate(QObject *view, QuickDelegateRow row,
                              const ViewGenerationsGetter &generations,
                              ActionOutcome &outcome) noexcept;
} // namespace qtiva::agent::playback::handlers
