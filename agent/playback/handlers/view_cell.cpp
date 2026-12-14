#include "view_cell.hpp"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QHeaderView>
#include <QJSEngine>
#include <QJSValue>
#include <QJsonArray>
#include <QLatin1String>
#include <QListView>
#include <QMetaEnum>
#include <QMetaObject>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRect>
#include <QRectF>
#include <QStringList>
#include <QTableView>
#include <QTreeView>
#include <QVariant>

#include <vector>

#include "common/ipc_playback_protocol.hpp"

namespace {
using namespace qtiva::agent::playback;
using handlers::ViewCellRequest;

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

// The same text the recorder takes
QString cellText(const QModelIndex &index) noexcept
{
    const auto data = index.data();
    return data.canConvert<QString>() ? data.toString() : QString();
}

bool isRowHidden(const QAbstractItemView *view, int row, const QModelIndex &parent) noexcept
{
    if (const auto *tree = qobject_cast<const QTreeView *>(view)) {
        return tree->isRowHidden(row, parent);
    }
    if (const auto *list = qobject_cast<const QListView *>(view)) {
        return list->isRowHidden(row);
    }
    if (const auto *table = qobject_cast<const QTableView *>(view)) {
        return table->isRowHidden(row);
    }
    return false;
}

bool isColumnHidden(const QAbstractItemView *view, int column) noexcept
{
    if (const auto *tree = qobject_cast<const QTreeView *>(view)) {
        return tree->isColumnHidden(column);
    }
    if (const auto *table = qobject_cast<const QTableView *>(view)) {
        return table->isColumnHidden(column);
    }
    return false;
}

// Columns a text is looked for in, left to right as on screen
std::vector<int> searchColumns(const QAbstractItemView *view) noexcept
{
    if (const auto *list = qobject_cast<const QListView *>(view)) {
        return { list->modelColumn() };
    }
    const QHeaderView *header = nullptr;
    if (const auto *tree = qobject_cast<const QTreeView *>(view)) {
        header = tree->header();
    }
    else if (const auto *table = qobject_cast<const QTableView *>(view)) {
        header = table->horizontalHeader();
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

// "row 5", or "row 5 at level 1" for a step of a tree path, where the same
// row number can stand at several levels
QString rowName(int row, std::optional<int> level) noexcept
{
    return level.has_value() ? QStringLiteral("row %1 at level %2").arg(row).arg(*level)
                             : QStringLiteral("row %1").arg(row);
}

bool rowIsThere(const QAbstractItemView *view, int row, const QModelIndex &parent,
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

bool columnIsThere(const QAbstractItemView *view, int column, const QModelIndex &parent,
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
        if (!rowIsThere(view, row, root, where, outcome)) {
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
        if (!rowIsThere(view, row, root, where, outcome)
            || !columnIsThere(view, column, root, where, outcome)) {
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
            if (!rowIsThere(view, row, parent, where, outcome, level)) {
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
        if (!rowIsThere(view, row, parent, where, outcome, lastLevel)
            || !columnIsThere(view, column, parent, where, outcome)) {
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

bool isTableView(const QObject *view) noexcept
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return view->inherits("QQuickTableView");
#else
    Q_UNUSED(view);
    return false;
#endif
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

void setNoMethod(ActionOutcome &outcome, const char *method) noexcept
{
    // A QML item view always has the methods called here
    Q_ASSERT_X(false, "showQuickViewCell", "a QML item view lacks a method it always has");
    outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
    outcome.diagnostic = QStringLiteral("cannot call '%1' of the view").arg(QLatin1String(method));
}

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

QModelIndex findViewCell(const QAbstractItemView *view, const ViewCellRequest &request,
                         ActionOutcome &outcome) noexcept
{
    Q_ASSERT_X(view != nullptr, "findViewCell", "no view");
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

std::optional<QPoint> showViewCell(QAbstractItemView *view, const ViewCellRequest &request,
                                   ActionOutcome &outcome) noexcept
{
    const auto index = findViewCell(view, request, outcome);
    if (!index.isValid()) {
        // The cell was there at the readiness check and is gone now
        if (outcome.ok()) {
            outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        }
        return std::nullopt;
    }
    // A person scrolls to a cell out of sight. Its parents are expanded
    // (findViewCell() demands it), so a tree expands nothing.
    view->scrollTo(index);
    const auto rect = view->visualRect(index).intersected(view->viewport()->rect());
    if (rect.isEmpty()) {
        setInvalid(outcome, QStringLiteral("the cell is not visible after scrolling to it"));
        return std::nullopt;
    }
    return rect.center();
}

bool quickViewCellExists(const QQuickItem *view, const ViewCellRequest &request,
                         ActionOutcome &outcome) noexcept
{
    Q_ASSERT_X(view != nullptr, "quickViewCellExists", "no view");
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
    if (request.column.has_value()) {
        setInvalid(outcome, QStringLiteral("only a widget tree takes a separate column"));
        return false;
    }

    const auto &position = *request.position;
    const auto where = describe(request);
    if (isTableView(view)) {
        const auto cell = position.toArray();
        if (!position.isArray() || cell.size() != 2) {
            setInvalid(outcome,
                       QStringLiteral("a TableView takes [row, column], got %1").arg(where));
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
        return true;
    }

    if (!position.isDouble()) {
        setInvalid(outcome,
                   QStringLiteral("a ListView or GridView takes an index, got %1").arg(where));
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

std::optional<QPointF> showQuickViewCell(QQuickItem *view, const ViewCellRequest &request,
                                         ActionOutcome &outcome) noexcept
{
    if (!quickViewCellExists(view, request, outcome)) {
        // The cell was there at the readiness check and is gone now
        if (outcome.ok()) {
            outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        }
        return std::nullopt;
    }

    QQuickItem *delegate = nullptr;
    if (isTableView(view)) {
        const auto rowColumn = request.position->toArray();
        // TableView cells are (column, row)
        const QPoint cell(rowColumn.at(1).toInt(), rowColumn.at(0).toInt());
        if (!positionViewAtCell(view, cell, outcome)) {
            return std::nullopt;
        }
        // A scroll past the loaded rows rebuilds the table at the next
        // polish, which a person would wait a frame for
        if (!QMetaObject::invokeMethod(view, "forceLayout")) {
            setNoMethod(outcome, "forceLayout");
            return std::nullopt;
        }
        if (!QMetaObject::invokeMethod(view, "itemAtCell", Q_RETURN_ARG(QQuickItem *, delegate),
                                       Q_ARG(QPoint, cell))) {
            setNoMethod(outcome, "itemAtCell");
            return std::nullopt;
        }
    }
    else {
        const auto index = request.position->toInt();
        if (!QMetaObject::invokeMethod(view, "positionViewAtIndex", Q_ARG(int, index),
                                       Q_ARG(int, positionMode(view, "Contain")))) {
            setNoMethod(outcome, "positionViewAtIndex");
            return std::nullopt;
        }
        if (!QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, delegate),
                                       Q_ARG(int, index))) {
            setNoMethod(outcome, "itemAtIndex");
            return std::nullopt;
        }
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
} // namespace qtiva::agent::playback::handlers
