#include "view_cell.hpp"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QJSEngine>
#include <QJSValue>
#include <QJsonObject>
#include <QJsonValue>
#include <QJsonArray>
#include <QLatin1String>
#include <QListView>
#include <QMetaEnum>
#include <QMetaObject>
#include <QMetaProperty>
#include <QMetaType>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRect>
#include <QRectF>
#include <QStringList>
#include <QTableView>
#include <QTreeView>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "common/ipc_playback_protocol.hpp"
#include "utils/property_value.hpp"
#include "utils/qt_compat.hpp"
#include "utils/table_view_cells.hpp"

namespace {
using namespace qtiva::agent::playback;
using handlers::ViewCellRequest;
using handlers::ViewGenerationsGetter;
using qtiva::agent::utils::hasLoadedTableCells;
using qtiva::agent::utils::isQuickTableView;
using qtiva::agent::utils::isQuickTreeView;
using qtiva::agent::utils::tableItemAtCell;
using qtiva::agent::utils::treeCellAtIndex;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using qtiva::agent::utils::loadedTableCells;
#endif

// Outcome and texts

// A request that cannot fit the view: waiting will not help
void setInvalid(ActionOutcome &outcome, const QString &diagnostic) noexcept
{
    outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
    outcome.diagnostic = diagnostic;
}

// A cell that is not there (yet): no error, the caller decides whether to wait
void setMissing(ActionOutcome &outcome, const QString &diagnostic) noexcept
{
    outcome.diagnostic = diagnostic;
}

void setNoMethod(ActionOutcome &outcome, const char *method) noexcept
{
    // A QML item view always has the methods called here
    Q_ASSERT_X(false, "setNoMethod", "a QML item view lacks a method it always has");
    outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
    outcome.diagnostic = QStringLiteral("cannot call '%1' of the view").arg(QLatin1String(method));
}

QString describe(const ViewCellRequest &request) noexcept
{
    const auto &position = *request.position;
    QString out;
    if (position.isArray()) {
        QStringList rows;
        for (const auto &row : position.toArray()) {
            rows.push_back(QString::number(row.toInt()));
        }
        out = QStringLiteral("[%1]").arg(rows.join(QLatin1String(", ")));
    }
    else {
        out = QString::number(position.toInt());
    }
    if (request.column.has_value()) {
        out += QStringLiteral(" column %1").arg(*request.column);
    }
    return out;
}

// The cell is there and no editor is open on it (yet)
void setEditorNotOpen(ActionOutcome &outcome, const ViewCellRequest &request) noexcept
{
    setMissing(outcome, QStringLiteral("the editor of cell %1 is not open: open it first, "
                                       "for example with delegateDblClick()")
                            .arg(describe(request)));
}

// The same text the recorder takes
QString cellText(const QModelIndex &index) noexcept
{
    const auto data = index.data();
    return data.canConvert<QString>() ? data.toString() : QString();
}

// "row 5", or "row 5 at level 1" for a step of a tree path, where the same
// row number can stand at several levels
QString rowName(int row, std::optional<int> level) noexcept
{
    return level.has_value() ? QStringLiteral("row %1 at level %2").arg(row).arg(*level)
                             : QStringLiteral("row %1").arg(row);
}

// Widget item views

enum class ViewKind {
    List,
    Table,
    Tree,
};

ViewKind viewKind(const QAbstractItemView *view) noexcept
{
    if (qobject_cast<const QTreeView *>(view) != nullptr) {
        return ViewKind::Tree;
    }
    if (qobject_cast<const QListView *>(view) != nullptr) {
        return ViewKind::List;
    }
    // A table, or a view of another kind, which the recorder addresses as one
    return ViewKind::Table;
}

// ViewKind::Table also stands for views of other kinds, which hide no rows or
// columns and have no header: they are told apart with qobject_cast

bool isRowHidden(const QAbstractItemView *view, int row, const QModelIndex &parent) noexcept
{
    switch (viewKind(view)) {
    case ViewKind::List:
        return static_cast<const QListView *>(view)->isRowHidden(row);
    case ViewKind::Table: {
        const auto *table = qobject_cast<const QTableView *>(view);
        return table != nullptr && table->isRowHidden(row);
    }
    case ViewKind::Tree:
        return static_cast<const QTreeView *>(view)->isRowHidden(row, parent);
    }
    Q_UNREACHABLE();
}

bool isColumnHidden(const QAbstractItemView *view, int column) noexcept
{
    switch (viewKind(view)) {
    case ViewKind::List:
        return false;
    case ViewKind::Table: {
        const auto *table = qobject_cast<const QTableView *>(view);
        return table != nullptr && table->isColumnHidden(column);
    }
    case ViewKind::Tree:
        return static_cast<const QTreeView *>(view)->isColumnHidden(column);
    }
    Q_UNREACHABLE();
}

// Columns a text is looked for in, left to right as on screen
std::vector<int> searchColumns(const QAbstractItemView *view) noexcept
{
    const QHeaderView *header = nullptr;
    switch (viewKind(view)) {
    case ViewKind::List:
        return { static_cast<const QListView *>(view)->modelColumn() };
    case ViewKind::Table:
        if (const auto *table = qobject_cast<const QTableView *>(view)) {
            header = table->horizontalHeader();
        }
        break;
    case ViewKind::Tree:
        header = static_cast<const QTreeView *>(view)->header();
        break;
    }
    const auto count
        = header != nullptr ? header->count() : view->model()->columnCount(view->rootIndex());
    std::vector<int> columns;
    for (int visual = 0; visual < count; ++visual) {
        const auto logical = header != nullptr ? header->logicalIndex(visual) : visual;
        if (logical >= 0 && !isColumnHidden(view, logical)) {
            columns.push_back(logical);
        }
    }
    return columns;
}

bool checkRow(const QAbstractItemView *view, int row, const QModelIndex &parent,
              const QString &where, ActionOutcome &outcome,
              std::optional<int> level = std::nullopt) noexcept
{
    const auto rows = view->model()->rowCount(parent);
    if (row >= rows) {
        setMissing(outcome, QStringLiteral("%1: %2 is out of range [0, %3)")
                                .arg(where, rowName(row, level))
                                .arg(rows));
        return false;
    }
    if (isRowHidden(view, row, parent)) {
        setMissing(outcome, QStringLiteral("%1: %2 is hidden").arg(where, rowName(row, level)));
        return false;
    }
    return true;
}

bool checkColumn(const QAbstractItemView *view, int column, const QModelIndex &parent,
                 const QString &where, ActionOutcome &outcome) noexcept
{
    const auto columns = view->model()->columnCount(parent);
    if (column >= columns) {
        setMissing(outcome, QStringLiteral("%1: column %2 is out of range [0, %3)")
                                .arg(where)
                                .arg(column)
                                .arg(columns));
        return false;
    }
    if (isColumnHidden(view, column)) {
        setMissing(outcome, QStringLiteral("%1: column %2 is hidden").arg(where).arg(column));
        return false;
    }
    return true;
}

QModelIndex findByPosition(const QAbstractItemView *view, const ViewCellRequest &request,
                           ActionOutcome &outcome) noexcept
{
    const auto *model = view->model();
    const auto root = view->rootIndex();
    const auto &position = *request.position;
    const auto where = describe(request);

    switch (viewKind(view)) {
    case ViewKind::List: {
        if (!position.isDouble()) {
            setInvalid(outcome, QStringLiteral("a list takes a row number, got %1").arg(where));
            return {};
        }
        const auto row = position.toInt();
        if (!checkRow(view, row, root, where, outcome)) {
            return {};
        }
        return model->index(row, static_cast<const QListView *>(view)->modelColumn(), root);
    }
    case ViewKind::Table: {
        const auto cell = position.toArray();
        if (!position.isArray() || cell.size() != 2) {
            setInvalid(outcome, QStringLiteral("a table takes [row, column], got %1").arg(where));
            return {};
        }
        if (request.column.has_value()) {
            setInvalid(outcome,
                       QStringLiteral("only a tree takes a separate column, got %1").arg(where));
            return {};
        }
        const auto row = cell.at(0).toInt();
        const auto column = cell.at(1).toInt();
        if (!checkRow(view, row, root, where, outcome)
            || !checkColumn(view, column, root, where, outcome)) {
            return {};
        }
        return model->index(row, column, root);
    }
    case ViewKind::Tree: {
        const auto rows = position.toArray();
        if (!position.isArray() || rows.isEmpty()) {
            setInvalid(outcome,
                       QStringLiteral("a tree takes the rows from the root, got %1").arg(where));
            return {};
        }
        const auto *tree = static_cast<const QTreeView *>(view);
        auto parent = root;
        for (int level = 0; level + 1 < rows.size(); ++level) {
            const auto row = rows.at(level).toInt();
            if (!checkRow(view, row, parent, where, outcome, level)) {
                return {};
            }
            // The rows under a node belong to its first column: the model
            // hangs children on (row, 0) only, whatever column is clicked
            const auto node = model->index(row, 0, parent);
            // A person sees no rows of a collapsed node, scrollTo() would
            // expand it on its own
            if (!tree->isExpanded(node)) {
                setMissing(outcome,
                           QStringLiteral("%1: %2 is collapsed").arg(where, rowName(row, level)));
                return {};
            }
            parent = node;
        }
        const auto row = rows.last().toInt();
        const auto column = request.column.value_or(0);
        const auto lastLevel = static_cast<int>(rows.size()) - 1;
        if (!checkRow(view, row, parent, where, outcome, lastLevel)
            || !checkColumn(view, column, parent, where, outcome)) {
            return {};
        }
        return model->index(row, column, parent);
    }
    }
    Q_UNREACHABLE();
}

// Rows in display order: a row's cells, then the rows of the node it opens
QModelIndex findByText(const QAbstractItemView *view, const QModelIndex &parent,
                       const std::vector<int> &columns, const QString &text) noexcept
{
    const auto *model = view->model();
    const auto *tree = qobject_cast<const QTreeView *>(view);
    const auto rows = model->rowCount(parent);
    for (int row = 0; row < rows; ++row) {
        if (isRowHidden(view, row, parent)) {
            continue;
        }
        for (const auto column : columns) {
            const auto cell = model->index(row, column, parent);
            if (cell.isValid() && cellText(cell) == text) {
                return cell;
            }
        }
        if (tree != nullptr) {
            const auto node = model->index(row, 0, parent);
            if (tree->isExpanded(node)) {
                const auto found = findByText(view, node, columns, text);
                if (found.isValid()) {
                    return found;
                }
            }
        }
    }
    return {};
}

// QML item views

enum class QuickViewKind {
    // ListView or GridView: cells by index
    List,
    // PathView: delegates by index, only those on the path exist
    Path,
    Table,
    Tree,
};

QuickViewKind quickViewKind(const QObject *view) noexcept
{
    // A TreeView is a TableView too, so it is asked about first
    if (isQuickTreeView(view)) {
        return QuickViewKind::Tree;
    }
    if (isQuickTableView(view)) {
        return QuickViewKind::Table;
    }
    if (view->inherits("QQuickPathView")) {
        return QuickViewKind::Path;
    }
    return QuickViewKind::List;
}

bool checkQuickRequest(const ViewCellRequest &request, ActionOutcome &outcome) noexcept
{
    // A QML view is addressed by a position, the recorder has no text for it
    if (request.text.has_value()) {
        setInvalid(outcome, QStringLiteral("a QML view is addressed by position, "
                                           "a text lookup is not supported"));
        return false;
    }
    if (!request.position.has_value()) {
        outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
        outcome.diagnostic = QStringLiteral("no position was provided");
        return false;
    }
    return true;
}

bool checkNoColumn(const ViewCellRequest &request, ActionOutcome &outcome) noexcept
{
    if (request.column.has_value()) {
        setInvalid(outcome, QStringLiteral("only a tree takes a separate column"));
        return false;
    }
    return true;
}

int positionMode(const QObject *view, const char *key) noexcept
{
    const auto *meta = view->metaObject();
    // The enum is declared in a private Qt Quick header only, so it is looked up by name in the
    // view's metadata
    const auto index = meta->indexOfEnumerator("PositionMode");
    Q_ASSERT_X(index >= 0, "positionMode", "a QML item view without PositionMode");
    bool ok = false;
    const auto value = index >= 0 ? meta->enumerator(index).keyToValue(key, &ok) : -1;
    Q_ASSERT_X(ok, "positionMode", "PositionMode without the requested key");
    return ok ? value : -1;
}

bool checkListIndex(const QQuickItem *view, const ViewCellRequest &request,
                    ActionOutcome &outcome) noexcept
{
    const auto &position = *request.position;
    if (!position.isDouble()) {
        setInvalid(outcome,
                   QStringLiteral("a ListView, GridView or PathView takes an index, got %1")
                       .arg(describe(request)));
        return false;
    }
    const auto index = position.toInt();
    const auto count = view->property("count").toInt();
    if (index >= count) {
        setMissing(outcome,
                   QStringLiteral("index %1 is out of range [0, %2)").arg(index).arg(count));
        return false;
    }
    return true;
}

// Scrolls a ListView or GridView to the delegate at `index` and returns it
QQuickItem *showListItem(QQuickItem *view, int index, ActionOutcome &outcome) noexcept
{
    // TODO: scroll with the wheel towards the index until its delegate shows up
    // (gestures/scroll_gesture), as the areas around the view are
    if (!QMetaObject::invokeMethod(view, "positionViewAtIndex", Q_ARG(int, index),
                                   Q_ARG(int, positionMode(view, "Contain")))) {
        setNoMethod(outcome, "positionViewAtIndex");
        return nullptr;
    }
    QQuickItem *delegate = nullptr;
    if (!QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, delegate),
                                   Q_ARG(int, index))) {
        setNoMethod(outcome, "itemAtIndex");
        return nullptr;
    }
    return delegate;
}

// QML TableView

QPoint requestedTableCell(const QJsonValue &position) noexcept
{
    const auto rowColumn = position.toArray();
    // TableView cells are (column, row), a script gives [row, column]
    return { rowColumn.at(1).toInt(), rowColumn.at(0).toInt() };
}

// The table loads its cells at a polish, after it is shown or resized, and
// cannot be scrolled before
bool checkTableCellsLoaded(const QQuickItem *view, ActionOutcome &outcome) noexcept
{
    const auto loaded = hasLoadedTableCells(view);
    if (!loaded) {
        setMissing(outcome, QStringLiteral("the TableView has not loaded its cells yet"));
    }
    return loaded;
}

bool checkTableCell(const QQuickItem *view, const ViewCellRequest &request,
                    ActionOutcome &outcome) noexcept
{
    const auto &position = *request.position;
    const auto where = describe(request);
    const auto cell = position.toArray();
    if (!position.isArray() || cell.size() != 2) {
        setInvalid(outcome, QStringLiteral("a TableView takes [row, column], got %1").arg(where));
        return false;
    }
    const auto row = cell.at(0).toInt();
    const auto column = cell.at(1).toInt();
    const auto rows = view->property("rows").toInt();
    const auto columns = view->property("columns").toInt();
    if (row >= rows) {
        setMissing(
            outcome,
            QStringLiteral("%1: row %2 is out of range [0, %3)").arg(where).arg(row).arg(rows));
        return false;
    }
    if (column >= columns) {
        setMissing(outcome, QStringLiteral("%1: column %2 is out of range [0, %3)")
                                .arg(where)
                                .arg(column)
                                .arg(columns));
        return false;
    }
    return checkTableCellsLoaded(view, outcome);
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
// TableView takes its PositionMode as a type that invokeMethod() cannot name
// without the private header. A call through the QML engine turns a number
// into it, the way QML code passes TableView.Contain.
bool positionViewAtCell(QQuickItem *view, const QPoint &cell, ActionOutcome &outcome) noexcept
{
    auto *engine = qmlEngine(view);
    if (engine == nullptr) {
        setInvalid(outcome, QStringLiteral("the TableView was not created by a QML engine"));
        return false;
    }
    auto self = engine->newQObject(view);
    auto method = self.property(QStringLiteral("positionViewAtCell"));
    if (!method.isCallable()) {
        setNoMethod(outcome, "positionViewAtCell");
        return false;
    }
    const auto result = method.callWithInstance(
        self, { engine->toScriptValue(cell), QJSValue(positionMode(view, "Contain")) });
    if (result.isError()) {
        setInvalid(outcome, QStringLiteral("positionViewAtCell failed: %1").arg(result.toString()));
        return false;
    }
    return true;
}

// Scrolls the table to `cell` and returns its delegate
QQuickItem *showTableCell(QQuickItem *view, const QPoint &cell, ActionOutcome &outcome) noexcept
{
    // TODO: scroll with the wheel towards the cell until its delegate shows up
    // Rows a tree node has just expanded count only after the next layout:
    // until then positionViewAtCell() ignores a cell among them
    if (!QMetaObject::invokeMethod(view, "forceLayout")) {
        setNoMethod(outcome, "forceLayout");
        return nullptr;
    }
    if (!positionViewAtCell(view, cell, outcome)) {
        return nullptr;
    }
    // A scroll past the loaded rows rebuilds the table at the next
    // polish, which a person would wait a frame for
    if (!QMetaObject::invokeMethod(view, "forceLayout")) {
        setNoMethod(outcome, "forceLayout");
        return nullptr;
    }
    return tableItemAtCell(view, cell);
}

#else
// Moves the content of a Flickable by (dx, dy) within its bounds. Returns
// false when it cannot move at all: it is at the bound in that direction.
bool scrollViewBy(QQuickItem *view, qreal dx, qreal dy) noexcept
{
    const auto moveAxis = [view](const char *position, const char *origin, const char *size,
                                 qreal extent, qreal delta) {
        const auto current = view->property(position).toReal();
        const auto min = view->property(origin).toReal();
        const auto max = std::max(min, min + view->property(size).toReal() - extent);
        const auto target = std::clamp(current + delta, min, max);
        if (std::abs(target - current) < 0.5) {
            return false;
        }
        view->setProperty(position, target);
        return true;
    };
    const auto movedX
        = dx != 0 && moveAxis("contentX", "originX", "contentWidth", view->width(), dx);
    const auto movedY
        = dy != 0 && moveAxis("contentY", "originY", "contentHeight", view->height(), dy);
    return movedX || movedY;
}

// Qt 5 TableView cannot scroll to a cell. A person scrolls towards it half a
// view at a time until its delegate shows up, then on until all of the cell
// is in sight, like TableView.Contain in Qt 6. forceLayout() loads the cells
// a step brings in at once rather than at the next polish.
QQuickItem *showTableCell(QQuickItem *view, const QPoint &cell, ActionOutcome &outcome) noexcept
{
    // Rows a tree node has just expanded take their places only at the next layout
    if (!QMetaObject::invokeMethod(view, "forceLayout")) {
        setNoMethod(outcome, "forceLayout");
        return nullptr;
    }
    // TODO: take the steps with the wheel rather than by setting contentX/contentY
    auto *delegate = tableItemAtCell(view, cell);
    while (delegate == nullptr) {
        const auto loaded = loadedTableCells(view);
        if (loaded.isNull()) {
            setInvalid(outcome, QStringLiteral("the TableView shows no cells"));
            return nullptr;
        }
        const auto dx = cell.x() < loaded.left() ? -1 : (cell.x() > loaded.right() ? 1 : 0);
        const auto dy = cell.y() < loaded.top() ? -1 : (cell.y() > loaded.bottom() ? 1 : 0);
        // No direction: a row or column of zero size, which has no delegate
        if ((dx == 0 && dy == 0)
            || !scrollViewBy(view, dx * view->width() / 2, dy * view->height() / 2)) {
            setInvalid(
                outcome,
                QStringLiteral("[%1, %2] has no visible delegate").arg(cell.y()).arg(cell.x()));
            return nullptr;
        }
        if (!QMetaObject::invokeMethod(view, "forceLayout")) {
            setNoMethod(outcome, "forceLayout");
            return nullptr;
        }
        delegate = tableItemAtCell(view, cell);
    }

    // The least scrolling that brings all of the cell in sight. A cell
    // larger than the view keeps its start in sight.
    const auto overflow = [](qreal start, qreal end, qreal extent) -> qreal {
        if (start < 0) {
            return start;
        }
        return end > extent ? std::min(end - extent, start) : 0;
    };
    const auto rect = delegate->mapRectToItem(view, delegate->boundingRect());
    if (scrollViewBy(view, overflow(rect.left(), rect.right(), view->width()),
                     overflow(rect.top(), rect.bottom(), view->height()))) {
        if (!QMetaObject::invokeMethod(view, "forceLayout")) {
            setNoMethod(outcome, "forceLayout");
            return nullptr;
        }
        delegate = tableItemAtCell(view, cell);
    }
    return delegate;
}
#endif

// QML TreeView

bool isTreeNodeExpanded(const QQuickItem *view, const QModelIndex &node) noexcept
{
    const auto row = treeCellAtIndex(view, node).y();
    auto expanded = false;
    if (row >= 0) {
        [[maybe_unused]] const auto called
            = QMetaObject::invokeMethod(const_cast<QQuickItem *>(view), "isExpanded",
                                        Q_RETURN_ARG(bool, expanded), Q_ARG(int, row));
        Q_ASSERT_X(called, "isTreeNodeExpanded", "a TreeView without isExpanded()");
    }
    return expanded;
}

// The model index of the requested cell of a TreeView: a path from the root
// and a column, like a widget tree. A person sees the rows of a node only
// while it is expanded. Invalid when the cell is not there, with the split
// of findWidgetCell() in `outcome`.
QModelIndex findTreeIndex(const QQuickItem *view, const ViewCellRequest &request,
                          ActionOutcome &outcome) noexcept
{
    const auto where = describe(request);
    const auto &position = *request.position;
    if (!position.isArray()) {
        setInvalid(outcome,
                   QStringLiteral("a TreeView takes the rows from the root, got %1").arg(where));
        return {};
    }
    auto *model = qobject_cast<QAbstractItemModel *>(view->property("model").value<QObject *>());
    if (model == nullptr) {
        setMissing(outcome, QStringLiteral("the TreeView has no item model"));
        return {};
    }

    const auto rows = position.toArray();
    QModelIndex parent;
    for (int level = 0; level < rows.size(); ++level) {
        const auto row = rows.at(level).toInt();
        const auto count = model->rowCount(parent);
        if (row >= count) {
            setMissing(outcome, QStringLiteral("%1: %2 is out of range [0, %3)")
                                    .arg(where, rowName(row, level))
                                    .arg(count));
            return {};
        }
        if (level + 1 == rows.size()) {
            break;
        }
        const auto node = model->index(row, 0, parent);
        if (!isTreeNodeExpanded(view, node)) {
            setMissing(outcome,
                       QStringLiteral("%1: %2 is collapsed").arg(where, rowName(row, level)));
            return {};
        }
        parent = node;
    }

    const auto column = request.column.value_or(0);
    const auto columns = model->columnCount(parent);
    if (column >= columns) {
        setMissing(outcome, QStringLiteral("%1: column %2 is out of range [0, %3)")
                                .arg(where)
                                .arg(column)
                                .arg(columns));
        return {};
    }
    return model->index(rows.last().toInt(), column, parent);
}

// Widget selections

// A value of a cell range as a script writes it: "ALL", 3, [1, 4]
QString describeRangeValue(const QJsonValue &value) noexcept
{
    if (value.isString()) {
        return QStringLiteral("\"%1\"").arg(value.toString());
    }
    if (value.isArray()) {
        QStringList numbers;
        for (const auto &number : value.toArray()) {
            numbers.push_back(QString::number(number.toInt()));
        }
        return QStringLiteral("[%1]").arg(numbers.join(QLatin1String(", ")));
    }
    return QString::number(value.toInt());
}

// A cell range as a script writes it, keys in its order:
// {parent: [0, 2], rows: 1, columns: "ALL"}
QString describeRange(const QJsonObject &range) noexcept
{
    using namespace qtiva::ipc::playback;
    QStringList fields;
    for (const auto *name : { key::kRangeParent, key::kRangeRows, key::kRangeColumns }) {
        const auto value = range.value(QLatin1String(name));
        if (!value.isUndefined()) {
            fields.push_back(
                QStringLiteral("%1: %2").arg(QLatin1String(name), describeRangeValue(value)));
        }
    }
    return QStringLiteral("{%1}").arg(fields.join(QLatin1String(", ")));
}

// One side of a cell range as [first, last] among `count` rows or columns.
// Empty when it does not fit: "ALL" of none, or past the last one.
std::optional<std::pair<int, int>> spanBounds(const QJsonValue &span, int count) noexcept
{
    // The daemon has checked the form: "ALL", a number or [first, last]
    if (span.isString()) {
        if (count == 0) {
            return std::nullopt;
        }
        return std::make_pair(0, count - 1);
    }
    const auto first = span.isArray() ? span.toArray().at(0).toInt() : span.toInt();
    const auto last = span.isArray() ? span.toArray().at(1).toInt() : first;
    if (last >= count) {
        return std::nullopt;
    }
    return std::make_pair(first, last);
}

// The parent of a cell range: the root of the view, or the node at a tree
// path. The model decides, not the screen: a selected row stays selected
// inside a collapsed node, which a person may have collapsed after selecting.
std::optional<QModelIndex> findRangeParent(const QAbstractItemView *view, const QJsonObject &range,
                                           const QString &where, ActionOutcome &outcome) noexcept
{
    const auto root = view->rootIndex();
    const auto path = range.value(QLatin1String(qtiva::ipc::playback::key::kRangeParent));
    if (path.isUndefined()) {
        return root;
    }
    if (viewKind(view) != ViewKind::Tree) {
        setInvalid(outcome, QStringLiteral("%1: only a tree takes a parent").arg(where));
        return std::nullopt;
    }
    const auto *model = view->model();
    auto parent = root;
    const auto rows = path.toArray();
    for (int level = 0; level < rows.size(); ++level) {
        const auto row = rows.at(level).toInt();
        const auto count = model->rowCount(parent);
        if (row >= count) {
            setMissing(outcome, QStringLiteral("%1: parent %2 is out of range [0, %3)")
                                    .arg(where, rowName(row, level))
                                    .arg(count));
            return std::nullopt;
        }
        // The rows under a node belong to its first column
        parent = model->index(row, 0, parent);
    }
    return parent;
}

std::optional<QItemSelectionRange> findSelectionRange(const QAbstractItemView *view,
                                                      const QJsonObject &range,
                                                      ActionOutcome &outcome) noexcept
{
    using namespace qtiva::ipc::playback;
    const auto where = describeRange(range);
    const auto parent = findRangeParent(view, range, where, outcome);
    if (!parent.has_value()) {
        return std::nullopt;
    }
    const auto *model = view->model();
    const auto rowCount = model->rowCount(*parent);
    const auto rows = spanBounds(range.value(QLatin1String(key::kRangeRows)), rowCount);
    if (!rows.has_value()) {
        setMissing(
            outcome,
            QStringLiteral("%1: the rows are out of range [0, %2)").arg(where).arg(rowCount));
        return std::nullopt;
    }

    const auto columnsSpan = range.value(QLatin1String(key::kRangeColumns));
    std::pair<int, int> columns;
    switch (viewKind(view)) {
    case ViewKind::List: {
        if (!columnsSpan.isUndefined()) {
            setInvalid(outcome, QStringLiteral("%1: a list takes rows only").arg(where));
            return std::nullopt;
        }
        // A list shows a single model column
        const auto column = static_cast<const QListView *>(view)->modelColumn();
        const auto columnCount = model->columnCount(*parent);
        if (column >= columnCount) {
            setMissing(outcome, QStringLiteral("%1: the list column %2 is out of range [0, %3)")
                                    .arg(where)
                                    .arg(column)
                                    .arg(columnCount));
            return std::nullopt;
        }
        columns = { column, column };
        break;
    }
    case ViewKind::Table:
    case ViewKind::Tree: {
        if (columnsSpan.isUndefined()) {
            setInvalid(outcome,
                       QStringLiteral("%1: a table or a tree takes columns as well").arg(where));
            return std::nullopt;
        }
        const auto columnCount = model->columnCount(*parent);
        const auto bounds = spanBounds(columnsSpan, columnCount);
        if (!bounds.has_value()) {
            setMissing(outcome, QStringLiteral("%1: the columns are out of range [0, %2)")
                                    .arg(where)
                                    .arg(columnCount));
            return std::nullopt;
        }
        columns = *bounds;
        break;
    }
    }
    return QItemSelectionRange(model->index(rows->first, columns.first, *parent),
                               model->index(rows->second, columns.second, *parent));
}

// QML delegates by their properties

enum class DelegateHost {
    // ListView, GridView, PathView: delegates by index, only some of them exist
    View,
    // Repeater: all delegates exist
    Repeater,
};

std::optional<DelegateHost> delegateHost(const QObject *view) noexcept
{
    if (view->inherits("QQuickListView") || view->inherits("QQuickGridView")
        || view->inherits("QQuickPathView")) {
        return DelegateHost::View;
    }
    if (view->inherits("QQuickRepeater")) {
        return DelegateHost::Repeater;
    }
    return std::nullopt;
}

QQuickItem *delegateAt(QObject *view, DelegateHost host, int index) noexcept
{
    const char *method = nullptr;
    switch (host) {
    case DelegateHost::View:
        method = "itemAtIndex";
        break;
    case DelegateHost::Repeater:
        method = "itemAt";
        break;
    }
    QQuickItem *delegate = nullptr;
    const auto called = QMetaObject::invokeMethod(
        view, method, Q_RETURN_ARG(QQuickItem *, delegate), Q_ARG(int, index));
    Q_ASSERT_X(called, "delegateAt", "a delegate host without its item lookup");
    return called ? delegate : nullptr;
}

namespace utils = qtiva::agent::utils;

// What the checked delegates told about the properties of a query, in the
// query's order
struct SeenProperties {
    // Some delegate has the property
    std::vector<bool> seen;
    // Some delegate compared the property without an error
    std::vector<bool> compared;
    // An error of a delegate that matched otherwise: the type cannot be read or
    // compared, or cannot have the expected value. An error of the search only
    // if no delegate compared the property: a delegate of another component may
    // have it of another type, and its value may still change.
    std::vector<std::optional<utils::MatchResult>> errors;
};

bool delegateMatches(const QQuickItem *delegate, const QJsonObject &query,
                     SeenProperties &seen) noexcept
{
    auto hasMismatch = false;
    std::vector<std::pair<std::size_t, utils::MatchResult>> failures;
    std::size_t i = 0;
    for (auto it = query.begin(), end = query.end(); it != end; ++it, ++i) {
        bool exists = false;
        QString error;
        const auto actual = utils::readNamedProperty(delegate, it.key(), exists, error);
        if (!exists) {
            hasMismatch = true;
            // A delegate without a property of the query does not match: a DelegateChooser
            // makes delegates of several components in one view. Every property the
            // delegate has is compared, so what it tells does not depend on the order
            // of the query.
            continue;
        }
        seen.seen[i] = true;
        auto match = actual.has_value()
                         ? utils::matchValue(*actual, it.value())
                         : utils::MatchResult{ utils::MatchKind::Unsupported, error };
        switch (match.kind) {
        case utils::MatchKind::Match:
            seen.compared[i] = true;
            break;
        case utils::MatchKind::Mismatch:
            seen.compared[i] = true;
            hasMismatch = true;
            break;
        case utils::MatchKind::Unsupported:
        case utils::MatchKind::InvalidExpected:
            failures.emplace_back(i, std::move(match));
            break;
        }
    }
    if (!hasMismatch) {
        for (auto &failure : failures) {
            auto &error = seen.errors[failure.first];
            if (!error.has_value()) {
                error = std::move(failure.second);
            }
        }
    }
    return !hasMismatch && failures.empty();
}

bool layoutView(QObject *view, const ViewGenerationsGetter &generations,
                ActionOutcome &outcome) noexcept
{
    if (!view->inherits("QQuickItemView")) {
        return true;
    }
    const auto before = generations();
    const QPointer<QObject> guard(view);
    // A ListView or GridView takes the changes of its model at its next layout:
    // until then its delegates may show other rows than their indexes tell. The
    // layout creates delegates, and their QML code may change the rows or destroy
    // the view. The view tells its new count here, for changes made before the
    // layout: only what the model tells counts, or a search in a list that keeps
    // growing would never start.
    if (!QMetaObject::invokeMethod(view, "forceLayout")) {
        setNoMethod(outcome, "forceLayout");
        return false;
    }
    if (guard.isNull() || generations().rows != before.rows) {
        setMissing(outcome, QStringLiteral("the rows changed while the view laid out"));
        return false;
    }
    return true;
}

QAbstractItemModel *itemModel(const QObject *view) noexcept
{
    return qobject_cast<QAbstractItemModel *>(view->property("model").value<QObject *>());
}

bool positionViewAt(QObject *view, int index, const char *mode, ActionOutcome &outcome) noexcept
{
    if (!QMetaObject::invokeMethod(view, "positionViewAtIndex", Q_ARG(int, index),
                                   Q_ARG(int, positionMode(view, mode)))) {
        setNoMethod(outcome, "positionViewAtIndex");
        return false;
    }
    return true;
}

} // namespace

namespace qtiva::agent::playback::handlers {
ViewCellRequest readViewCellRequest(const QJsonObject &params) noexcept
{
    using namespace qtiva::ipc::playback;
    ViewCellRequest request;
    const auto position = params.value(QLatin1String(key::kIndexPath));
    if (position.isDouble() || position.isArray()) {
        request.position = position;
    }
    const auto column = params.value(QLatin1String(key::kColumn));
    if (column.isDouble()) {
        request.column = column.toInt();
    }
    const auto text = params.value(QLatin1String(key::kTextMatch));
    if (text.isString()) {
        request.text = text.toString();
    }
    return request;
}

QModelIndex findWidgetCell(const QAbstractItemView *view, const ViewCellRequest &request,
                           ActionOutcome &outcome) noexcept
{
    Q_ASSERT_X(view != nullptr, "findWidgetCell", "no view");
    if (view->model() == nullptr) {
        setMissing(outcome, QStringLiteral("the view has no model"));
        return {};
    }

    if (request.position.has_value()) {
        const auto index = findByPosition(view, request, outcome);
        if (!index.isValid() || !request.text.has_value()) {
            return index;
        }
        const auto actual = cellText(index);
        if (actual != *request.text) {
            // The model may not be updated yet, like a property verify waits for
            setMissing(outcome, QStringLiteral("text at %1 is '%2', expected '%3'")
                                    .arg(describe(request), actual, *request.text));
            return {};
        }
        return index;
    }

    if (request.text.has_value()) {
        const auto index = findByText(view, view->rootIndex(), searchColumns(view), *request.text);
        if (!index.isValid()) {
            setMissing(outcome, QStringLiteral("no visible cell has text '%1'").arg(*request.text));
        }
        return index;
    }

    // The daemon sends a position, a text or both
    outcome.errorCode = qtiva::ipc::playback::Error::InvalidRequest;
    outcome.diagnostic = QStringLiteral("neither a position nor a text was provided");
    return {};
}

QWidget *findWidgetCellEditor(const QAbstractItemView *view, const ViewCellRequest &request,
                              ActionOutcome &outcome) noexcept
{
    const auto index = findWidgetCell(view, request, outcome);
    if (!index.isValid()) {
        return nullptr;
    }
    // A cell edits its buddy, where the view opens the editor. A valid
    // index always has its model.
    auto *editor = view->indexWidget(index.model()->buddy(index));
    if (editor == nullptr) {
        setEditorNotOpen(outcome, request);
    }
    return editor;
}

std::optional<QPoint> showWidgetCell(QAbstractItemView *view, const ViewCellRequest &request,
                                     ActionOutcome &outcome) noexcept
{
    const auto index = findWidgetCell(view, request, outcome);
    if (!index.isValid()) {
        // The cell was there at the readiness check and is gone now
        if (outcome.ok()) {
            outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        }
        return std::nullopt;
    }
    // A person scrolls to a cell out of sight. Its parents are expanded
    // (findWidgetCell() demands it), so a tree expands nothing.
    // TODO: scroll with the wheel to visualRect(index); the scroll bar of a view counts in
    // rows with ScrollPerItem, not in pixels
    view->scrollTo(index);
    const auto rect = view->visualRect(index).intersected(view->viewport()->rect());
    if (rect.isEmpty()) {
        setInvalid(outcome, QStringLiteral("the cell is not visible after scrolling to it"));
        return std::nullopt;
    }
    return rect.center();
}

std::optional<QItemSelection> findWidgetSelection(const QAbstractItemView *view,
                                                  const QJsonArray &ranges,
                                                  ActionOutcome &outcome) noexcept
{
    Q_ASSERT_X(view != nullptr, "findWidgetSelection", "no view");
    if (view->model() == nullptr || view->selectionModel() == nullptr) {
        setMissing(outcome, QStringLiteral("the view has no model"));
        return std::nullopt;
    }
    QItemSelection selection;
    for (const auto &range : ranges) {
        const auto found = findSelectionRange(view, range.toObject(), outcome);
        if (!found.has_value()) {
            return std::nullopt;
        }
        selection.append(*found);
    }
    return selection;
}

bool checkQuickCell(const QQuickItem *view, const ViewCellRequest &request,
                    ActionOutcome &outcome) noexcept
{
    Q_ASSERT_X(view != nullptr, "checkQuickCell", "no view");
    if (!checkQuickRequest(request, outcome)) {
        return false;
    }
    switch (quickViewKind(view)) {
    case QuickViewKind::List:
    case QuickViewKind::Path:
        return checkNoColumn(request, outcome) && checkListIndex(view, request, outcome);
    case QuickViewKind::Table:
        return checkNoColumn(request, outcome) && checkTableCell(view, request, outcome);
    case QuickViewKind::Tree:
        return findTreeIndex(view, request, outcome).isValid()
               && checkTableCellsLoaded(view, outcome);
    }
    Q_UNREACHABLE();
}

std::optional<QPointF> showQuickCell(QQuickItem *view, const ViewCellRequest &request,
                                     ActionOutcome &outcome) noexcept
{
    if (!checkQuickCell(view, request, outcome)) {
        // The cell was there at the readiness check and is gone now
        if (outcome.ok()) {
            outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        }
        return std::nullopt;
    }

    QQuickItem *delegate = nullptr;
    switch (quickViewKind(view)) {
    case QuickViewKind::List:
        delegate = showListItem(view, request.position->toInt(), outcome);
        break;
    case QuickViewKind::Path:
        // TODO: drag the path until the delegate shows up, as a person does
        if (!QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, delegate),
                                       Q_ARG(int, request.position->toInt()))) {
            setNoMethod(outcome, "itemAtIndex");
        }
        break;
    case QuickViewKind::Table:
        delegate = showTableCell(view, requestedTableCell(*request.position), outcome);
        break;
    case QuickViewKind::Tree:
        delegate = showTableCell(view, treeCellAtIndex(view, findTreeIndex(view, request, outcome)),
                                 outcome);
        break;
    }
    if (!outcome.ok()) {
        return std::nullopt;
    }

    const auto where = describe(request);
    if (delegate == nullptr || !delegate->isVisible()) {
        setInvalid(outcome,
                   QStringLiteral("%1 has no visible delegate after scrolling to it").arg(where));
        return std::nullopt;
    }
    // The view clips its content: only the part of the delegate inside it
    // can be clicked
    const auto rect
        = delegate->mapRectToItem(view, delegate->boundingRect()).intersected(view->boundingRect());
    if (rect.isEmpty()) {
        setInvalid(outcome, QStringLiteral("%1 is not visible after scrolling to it").arg(where));
        return std::nullopt;
    }
    return rect.center();
}

QQuickItem *findQuickCellEditor(const QQuickItem *view, const ViewCellRequest &request,
                                ActionOutcome &outcome) noexcept
{
    if (!checkQuickCell(view, request, outcome)) {
        return nullptr;
    }
    QQuickItem *delegate = nullptr;
    switch (quickViewKind(view)) {
    case QuickViewKind::List:
    case QuickViewKind::Path:
        if (!QMetaObject::invokeMethod(const_cast<QQuickItem *>(view), "itemAtIndex",
                                       Q_RETURN_ARG(QQuickItem *, delegate),
                                       Q_ARG(int, request.position->toInt()))) {
            setNoMethod(outcome, "itemAtIndex");
            return nullptr;
        }
        break;
    case QuickViewKind::Table:
        delegate = tableItemAtCell(view, requestedTableCell(*request.position));
        break;
    case QuickViewKind::Tree:
        delegate
            = tableItemAtCell(view, treeCellAtIndex(view, findTreeIndex(view, request, outcome)));
        break;
    }
    if (delegate == nullptr) {
        setEditorNotOpen(outcome, request);
        return nullptr;
    }
    // There is no public way to the edit item of a TableView: it is the
    // item that has the focus, inside the delegate it edits
    auto *window = view->window();
    auto *focus = window != nullptr ? window->activeFocusItem() : nullptr;
    if (focus != nullptr && delegate->isAncestorOf(focus)) {
        return focus;
    }
    // A visible field of the delegate itself takes the text without a click,
    // as a field outside a view does: the keys give it the focus. An edit
    // delegate is there only while it is open. The delegate itself may be
    // the field.
    std::vector<QQuickItem *> pending{ delegate };
    while (!pending.empty()) {
        auto *item = pending.back();
        pending.pop_back();
        if (!item->isVisible()) {
            continue;
        }
        if (item->inherits("QQuickTextInput") || item->inherits("QQuickTextEdit")) {
            return item;
        }
        const auto children = item->childItems();
        pending.insert(pending.end(), children.begin(), children.end());
    }
    setEditorNotOpen(outcome, request);
    return nullptr;
}

std::optional<QuickTreeNode> findQuickTreeNode(const QQuickItem *view,
                                               const ViewCellRequest &request,
                                               ActionOutcome &outcome) noexcept
{
    Q_ASSERT_X(view != nullptr && isQuickTreeView(view), "findQuickTreeNode", "not a TreeView");
    if (!checkQuickRequest(request, outcome)) {
        return std::nullopt;
    }
    const auto index = findTreeIndex(view, request, outcome);
    if (!index.isValid()) {
        return std::nullopt;
    }
    return QuickTreeNode{ index, treeCellAtIndex(view, index).y() };
}

std::vector<QuickDelegateRow> findQuickDelegates(QObject *view, const QJsonObject &query,
                                                 DelegateSearch search,
                                                 const ViewGenerationsGetter &generations,
                                                 ActionOutcome &outcome) noexcept
{
    const auto host = delegateHost(view);
    if (!host.has_value()) {
        const char *function = nullptr;
        switch (search) {
        case DelegateSearch::First:
            function = "findDelegate()";
            break;
        case DelegateSearch::All:
            function = "findDelegates()";
            break;
        }
        outcome.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
        outcome.objectClass = qtiva::agent::utils::correctedClassName(view);
        outcome.diagnostic
            = QStringLiteral("%1 takes a QML ListView, GridView, PathView or Repeater")
                  .arg(QLatin1String(function));
        return {};
    }
    if (!layoutView(view, generations, outcome)) {
        return {};
    }
    const auto count = view->property("count").toInt();
    const auto start = generations();
    const auto size = static_cast<std::size_t>(query.size());
    SeenProperties seen{ std::vector<bool>(size, false), std::vector<bool>(size, false),
                         std::vector<std::optional<utils::MatchResult>>(size) };
    // Scrolling creates delegates, and their QML code may change the rows or
    // destroy the view. So may a getter of a delegate property.
    const QPointer<QObject> guard(view);
    const auto rowsChanged = [&] {
        if (guard.isNull() || !generations().sameRows(start)) {
            setMissing(outcome,
                       QStringLiteral("the rows changed while the delegates were checked"));
            return true;
        }
        return false;
    };

    // Top down: the matching rows in the order of the model, wherever the
    // view is scrolled. The rows the view has not created are scrolled to.
    // The roles of a model cannot skip rows: a property of the delegate may
    // have another type than its role, an enum for an int role.
    std::vector<QuickDelegateRow> found;
    for (int index = 0; index < count; ++index) {
        auto *delegate = delegateAt(view, *host, index);
        if (delegate == nullptr && *host == DelegateHost::View) {
            if (!positionViewAt(view, index, "Beginning", outcome) || rowsChanged()) {
                return {};
            }
            delegate = delegateAt(view, *host, index);
        }
        // A row without a delegate cannot be skipped: it may be a match once
        // its delegate is there
        if (delegate == nullptr) {
            setMissing(outcome, QStringLiteral("no delegate shows row %1 yet").arg(index));
            return {};
        }
        const auto matches = delegateMatches(delegate, query, seen);
        if (rowsChanged()) {
            return {};
        }
        if (!matches) {
            continue;
        }
        QuickDelegateRow match;
        match.index = index;
        match.modelGeneration = start.model;
        if (auto *model = itemModel(view)) {
            match.byModel = true;
            match.row = model->index(index, 0);
        }
        found.push_back(std::move(match));
        if (search == DelegateSearch::First) {
            return found;
        }
    }
    if (!found.empty()) {
        // The view asks for the next rows when it creates the last delegate, and
        // the model gives them after this attempt
        const auto *model = itemModel(view);
        if (model != nullptr && model->canFetchMore(QModelIndex())) {
            setMissing(outcome, QStringLiteral("the model has not loaded all its rows yet"));
            return {};
        }
        return found;
    }

    // Every row is checked here. A property no delegate has is a wrong name,
    // and a property no delegate could compare is an error, unless there are
    // no rows yet: their delegates may come from other components.
    const auto allRows = count > 0;
    std::size_t i = 0;
    for (auto it = query.begin(), end = query.end(); it != end; ++it, ++i) {
        if (!seen.seen[i]) {
            if (allRows) {
                outcome.errorCode = qtiva::ipc::playback::Error::PropertyNotFound;
                outcome.missingProperty = it.key();
                return {};
            }
            setMissing(outcome,
                       QStringLiteral("no checked delegate has the property %1 yet").arg(it.key()));
            return {};
        }
        const auto &error = seen.errors[i];
        if (allRows && error.has_value() && !seen.compared[i]) {
            outcome.errorCode = error->kind == utils::MatchKind::Unsupported
                                    ? qtiva::ipc::playback::Error::UnsupportedValue
                                    : qtiva::ipc::playback::Error::InvalidExpectedValue;
            outcome.missingProperty = it.key();
            outcome.diagnostic = error->diagnostic;
            return {};
        }
    }
    setMissing(outcome,
               QStringLiteral("none of %1 delegates has these property values").arg(count));
    return {};
}

QQuickItem *showQuickDelegate(QObject *view, QuickDelegateRow row,
                              const ViewGenerationsGetter &generations,
                              ActionOutcome &outcome) noexcept
{
    const auto host = delegateHost(view);
    Q_ASSERT_X(host.has_value(), "showQuickDelegate", "a row of a view without delegates");
    if (!host.has_value()) {
        outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
        outcome.diagnostic = QStringLiteral("a delegate row of a view without delegates");
        return nullptr;
    }
    const auto gone = [&outcome](const QString &diagnostic) -> QQuickItem * {
        outcome.errorCode = qtiva::ipc::playback::Error::ObjectNotFound;
        outcome.diagnostic = diagnostic;
        return nullptr;
    };
    if (!layoutView(view, generations, outcome)) {
        return nullptr;
    }
    const auto before = generations();
    if (before.model != row.modelGeneration) {
        return gone(QStringLiteral("the view has another model now"));
    }
    if (row.byModel && !row.row.isValid()) {
        return gone(QStringLiteral("the row of the delegate was removed"));
    }
    const auto index = row.byModel ? row.row.row() : row.index;
    if (index >= view->property("count").toInt()) {
        return gone(QStringLiteral("the row of the delegate was removed"));
    }

    // A PathView keeps the delegates of its cache off the path, its attached
    // object (a child of the delegate) tells them
    const auto pathView = view->inherits("QQuickPathView");
    const auto offPath = [pathView](const QQuickItem *delegate) {
        if (!pathView) {
            return false;
        }
        const auto children = delegate->children();
        return std::any_of(children.cbegin(), children.cend(), [](const QObject *child) {
            return child->inherits("QQuickPathViewAttached") && !child->property("onPath").toBool();
        });
    };
    auto *delegate = delegateAt(view, *host, index);
    if ((delegate == nullptr || offPath(delegate)) && *host == DelegateHost::View) {
        // Scrolling creates delegates, and their QML code may change the rows
        // or destroy the view
        const QPointer<QObject> guard(view);
        if (!positionViewAt(view, index, "Contain", outcome)) {
            return nullptr;
        }
        if (guard.isNull() || !generations().sameRows(before)) {
            setMissing(outcome, QStringLiteral("the rows changed while the view scrolled"));
            return nullptr;
        }
        delegate = delegateAt(view, *host, index);
    }
    if (delegate == nullptr || offPath(delegate)) {
        // The row is there, its delegate may still be on its way
        setMissing(outcome, QStringLiteral("no delegate shows row %1").arg(index));
        return nullptr;
    }
    return delegate;
}
} // namespace qtiva::agent::playback::handlers
