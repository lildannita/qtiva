#include "analyzer_utils.hpp"

#include <QAbstractItemModel>
#include <QItemSelectionModel>
#include <QListView>
#include <QMap>
#include <QSet>
#include <QStringList>
#include <QTreeView>

#include <utility>

namespace {
using namespace qtiva::agent::record;
static const std::pair<Qt::MouseButton, QLatin1String> kMouseButtons[] = {
    { Qt::NoButton, QLatin1String("NoButton") },
    { Qt::LeftButton, QLatin1String("LeftButton") },
    { Qt::RightButton, QLatin1String("RightButton") },
    { Qt::MiddleButton, QLatin1String("MiddleButton") },
    { Qt::BackButton, QLatin1String("BackButton") },
    { Qt::ForwardButton, QLatin1String("ForwardButton") },
};

static const std::pair<qtiva::common::ChangeType, QLatin1String> kChangeTypes[] = {
    { qtiva::common::ChangeType::Up, QLatin1String("Up") },
    { qtiva::common::ChangeType::DblUp, QLatin1String("DblUp") },
    { qtiva::common::ChangeType::Down, QLatin1String("Down") },
    { qtiva::common::ChangeType::DblDown, QLatin1String("DblDown") },
    { qtiva::common::ChangeType::SingleStepAdd, QLatin1String("SingleStepAdd") },
    { qtiva::common::ChangeType::SingleStepSub, QLatin1String("SingleStepSub") },
    { qtiva::common::ChangeType::PageStepAdd, QLatin1String("PageStepAdd") },
    { qtiva::common::ChangeType::PageStepSub, QLatin1String("PageStepSub") },
    { qtiva::common::ChangeType::ToMinimum, QLatin1String("ToMinimum") },
    { qtiva::common::ChangeType::ToMaximum, QLatin1String("ToMaximum") },
};
} // namespace

namespace qtiva::agent::record::utils {
QString mouseButtonToString(Qt::MouseButton button) noexcept
{
    for (const auto &p : kMouseButtons) {
        if (p.first == button) {
            return p.second;
        }
    }
    return QStringLiteral("<unknown>");
}

std::optional<Qt::MouseButton> mouseButtonFromString(const QString &s) noexcept
{
    for (const auto &p : kMouseButtons) {
        if (p.second == s) {
            return p.first;
        }
    }
    return std::nullopt;
}

std::optional<qtiva::common::ChangeType> changeTypeFromString(const QString &s) noexcept
{
    for (const auto &p : kChangeTypes) {
        if (p.second == s) {
            return p.first;
        }
    }
    return std::nullopt;
}

QString changeTypeToString(common::ChangeType changeType) noexcept
{
    for (const auto &p : kChangeTypes) {
        if (p.first == changeType) {
            return p.second;
        }
    }
    Q_UNREACHABLE();
}

QJsonArray treeIndexPath(const QModelIndex &index, const QModelIndex &root) noexcept
{
    QJsonArray rows;
    auto current = index;
    while (current.isValid() && current != root) {
        rows.prepend(current.row());
        current = current.parent();
    }
    return rows;
}

ViewPosition viewPosition(const QAbstractItemView *view, const QModelIndex &index) noexcept
{
    if (qobject_cast<const QTreeView *>(view) != nullptr) {
        return { treeIndexPath(index, view->rootIndex()), index.column() };
    }
    if (qobject_cast<const QListView *>(view) != nullptr) {
        // A list shows a single model column (modelColumn), the row is enough
        return { index.row() };
    }
    return { QJsonArray{ index.row(), index.column() } };
}

QString selectedCellsData(const QItemSelectionModel *selectionModel) noexcept
{
    if (selectionModel == nullptr) {
        return {};
    }
    const auto *model = selectionModel->model();
    if (model == nullptr) {
        return {};
    }

    QMap<int, QSet<int>> rowsToColumns;
    const auto indexes = selectionModel->selectedIndexes();
    for (const auto &idx : indexes) {
        rowsToColumns[idx.row()].insert(idx.column());
    }

    QSet<int> fullRows;
    for (auto it = rowsToColumns.constBegin(); it != rowsToColumns.constEnd(); ++it) {
        if (it.value().size() == model->columnCount()) {
            fullRows.insert(it.key());
        }
    }

    QSet<int> fullColumns;
    const auto columnCount = model->columnCount();
    for (auto column = 0; column < columnCount; ++column) {
        bool isFull = true;
        for (int row = 0; row < model->rowCount(); ++row) {
            auto rowIt = rowsToColumns.find(row);
            if (rowIt == rowsToColumns.end() || !rowIt.value().contains(column)) {
                isFull = false;
                break;
            }
        }
        if (isFull) {
            fullColumns.insert(column);
        }
    }

    if (fullRows.size() == model->rowCount() && fullColumns.size() == model->columnCount()) {
        return QStringLiteral("{row: 'ALL', column: 'ALL'}");
    }

    QStringList parts;
    for (auto row : fullRows) {
        parts.push_back(QStringLiteral("{row: %1, column: 'ALL'}").arg(row));
    }
    for (auto column : fullColumns) {
        parts.push_back(QStringLiteral("{row: 'ALL', column: %1}").arg(column));
    }
    for (auto it = rowsToColumns.constBegin(); it != rowsToColumns.constEnd(); ++it) {
        if (fullRows.contains(it.key())) {
            continue;
        }
        QStringList columns;
        for (auto column : it.value()) {
            if (!fullColumns.contains(column)) {
                columns.push_back(QString::number(column));
            }
        }
        if (!columns.isEmpty()) {
            parts.push_back(QStringLiteral("{row: %1, column: [%2]}")
                                .arg(it.key())
                                .arg(columns.join(QLatin1String(", "))));
        }
    }
    return parts.join(QLatin1String(", "));
}
} // namespace qtiva::agent::record::utils
