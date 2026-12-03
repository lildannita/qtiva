#include "view_cell.hpp"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QHeaderView>
#include <QJsonArray>
#include <QLatin1String>
#include <QListView>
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
} // namespace qtiva::agent::playback::handlers
