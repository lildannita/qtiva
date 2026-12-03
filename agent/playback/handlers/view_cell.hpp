#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QModelIndex>
#include <QString>

#include <optional>

#include "playback/ActionOutcome.hpp"

QT_BEGIN_NAMESPACE
class QAbstractItemView;
QT_END_NAMESPACE

namespace qtiva::agent::playback::handlers {
/// An item view cell as a script addresses it: by position, by text, or by
/// both, when the position picks the cell and the text is checked against
/// it. The daemon has checked the types, findViewCell() checks whether the
/// position fits the view.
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
QModelIndex findViewCell(const QAbstractItemView *view, const ViewCellRequest &request,
                         ActionOutcome &outcome) noexcept;
} // namespace qtiva::agent::playback::handlers
