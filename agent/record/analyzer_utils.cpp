#include "analyzer_utils.hpp"

#include <QAbstractItemModel>
#include <QItemSelectionModel>
#include <QListView>
#include <QJsonObject>
#include <QTreeView>

#include <map>
#include <set>
#include <utility>
#include <vector>

#include "common/ipc_playback_protocol.hpp"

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

// A range of rows or columns as a script writes it: "ALL" when it covers all
// `count` of them, a number for one, [first, last] for more
QJsonValue cellSpan(int first, int last, int count) noexcept
{
    if (first == 0 && last == count - 1) {
        return QLatin1String(qtiva::ipc::playback::key::kRangeAll);
    }
    if (first == last) {
        return first;
    }
    return QJsonArray{ first, last };
}

// Splits sorted numbers into runs of consecutive ones: {1, 2, 3, 7} gives
// [1, 3] and [7, 7]
std::vector<std::pair<int, int>> consecutiveRuns(const std::set<int> &numbers) noexcept
{
    std::vector<std::pair<int, int>> runs;
    for (const auto number : numbers) {
        if (!runs.empty() && runs.back().second + 1 == number) {
            runs.back().second = number;
        }
        else {
            runs.emplace_back(number, number);
        }
    }
    return runs;
}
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

QJsonArray selectedCellRanges(const QAbstractItemView *view) noexcept
{
    const auto *selectionModel = view->selectionModel();
    const auto *model = view->model();
    if (selectionModel == nullptr || model == nullptr) {
        return {};
    }
    const auto root = view->rootIndex();
    const auto isTree = qobject_cast<const QTreeView *>(view) != nullptr;
    const auto *list = qobject_cast<const QListView *>(view);

    // The selected columns of each row, by parent. A path key keeps the
    // parents, and so the script, in the order of the model.
    struct Parent {
        QModelIndex index;
        std::map<int, std::set<int>> columnsByRow;
    };
    std::map<std::vector<int>, Parent> parents;
    for (const auto &index : selectionModel->selectedIndexes()) {
        // A list shows a single model column (modelColumn), the row is enough
        if (list != nullptr && index.column() != list->modelColumn()) {
            continue;
        }
        std::vector<int> path;
        for (const auto row : treeIndexPath(index.parent(), root)) {
            path.push_back(row.toInt());
        }
        auto &parent = parents[path];
        parent.index = index.parent();
        auto &columns = parent.columnsByRow[index.row()];
        if (list == nullptr) {
            columns.insert(index.column());
        }
    }

    // Consecutive rows with the same columns make one rectangle per run of
    // consecutive columns, as QItemSelectionRange does
    QJsonArray ranges;
    for (const auto &entry : parents) {
        // Named apart: a lambda cannot capture a structured binding in C++17
        const auto &path = entry.first;
        const auto &parent = entry.second;
        const auto rowCount = model->rowCount(parent.index);
        const auto columnCount = model->columnCount(parent.index);
        auto addRanges = [&](int firstRow, int lastRow, const std::set<int> &columns) {
            QJsonObject base;
            if (isTree && !path.empty()) {
                QJsonArray parentPath;
                for (const auto row : path) {
                    parentPath.append(row);
                }
                base.insert(QLatin1String(qtiva::ipc::playback::key::kRangeParent), parentPath);
            }
            base.insert(QLatin1String(qtiva::ipc::playback::key::kRangeRows),
                        cellSpan(firstRow, lastRow, rowCount));
            if (list != nullptr) {
                ranges.append(base);
                return;
            }
            for (const auto &[first, last] : consecutiveRuns(columns)) {
                auto range = base;
                range.insert(QLatin1String(qtiva::ipc::playback::key::kRangeColumns),
                             cellSpan(first, last, columnCount));
                ranges.append(range);
            }
        };

        auto it = parent.columnsByRow.cbegin();
        while (it != parent.columnsByRow.cend()) {
            const auto firstRow = it->first;
            auto lastRow = firstRow;
            const auto &columns = it->second;
            ++it;
            while (it != parent.columnsByRow.cend() && it->first == lastRow + 1
                   && it->second == columns) {
                lastRow = it->first;
                ++it;
            }
            addRanges(firstRow, lastRow, columns);
        }
    }
    return ranges;
}
} // namespace qtiva::agent::record::utils
