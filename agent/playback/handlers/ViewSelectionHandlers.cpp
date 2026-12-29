#include "ViewSelectionHandlers.hpp"

#include <QAbstractItemView>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QLatin1String>
#include <QObject>

#include <optional>

#include "class_check.hpp"
#include "view_cell.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace {
using namespace qtiva::agent::playback;
using namespace qtiva::agent::playback::handlers;

constexpr ClassList kSelectionClasses = {
    "QAbstractItemView",
};

QJsonArray cellRanges(const QJsonObject &params) noexcept
{
    return params.value(QLatin1String(qtiva::ipc::playback::key::kCells)).toArray();
}

// A person cannot make a selection the view does not allow: waiting will
// not help
bool checkSelectionMode(const QAbstractItemView *view, const QItemSelection &selection,
                        ActionOutcome &outcome) noexcept
{
    switch (view->selectionMode()) {
    case QAbstractItemView::NoSelection:
        outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        outcome.diagnostic = QStringLiteral("the view allows no selection");
        return false;
    case QAbstractItemView::SingleSelection: {
        qint64 cells = 0;
        for (const auto &range : selection) {
            cells += static_cast<qint64>(range.height()) * range.width();
        }
        if (cells > 1) {
            outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
            outcome.diagnostic
                = QStringLiteral("the view allows a single cell to be selected, got %1").arg(cells);
            return false;
        }
        return true;
    }
    case QAbstractItemView::MultiSelection:
    case QAbstractItemView::ExtendedSelection:
    case QAbstractItemView::ContiguousSelection:
        return true;
    }
    Q_UNREACHABLE();
}

bool selectionReady(const ActionContext &ctx, ActionOutcome &outcome) noexcept
{
    // Called on the dispatcher's GUI step right after it set the target
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kSelectionClasses, outcome)) {
        return false;
    }
    const auto *view = qobject_cast<const QAbstractItemView *>(target);
    // Ranges or a current cell that are not there yet leave only a
    // diagnostic: the dispatcher keeps waiting and reports it on timeout
    const auto selection = findWidgetSelection(view, cellRanges(ctx.params), outcome);
    if (!selection.has_value() || !checkSelectionMode(view, *selection, outcome)) {
        return false;
    }
    const auto current = readViewCellRequest(ctx.params);
    return !current.position.has_value() || findWidgetCell(view, current, outcome).isValid();
}

void selectWidgetCells(QAbstractItemView *view, const QJsonArray &ranges,
                       const ViewCellRequest &current, ActionOutcome &inner) noexcept
{
    const auto selection = findWidgetSelection(view, ranges, inner);
    if (!selection.has_value()) {
        // The cells were there at the readiness check and are gone now
        if (inner.ok()) {
            inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        }
        return;
    }
    QModelIndex currentIndex;
    if (current.position.has_value()) {
        currentIndex = findWidgetCell(view, current, inner);
        if (!currentIndex.isValid()) {
            if (inner.ok()) {
                inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
            }
            return;
        }
    }
    // TODO: select with Ctrl+clicks and Shift+clicks, as a person does
    view->selectionModel()->select(*selection, QItemSelectionModel::ClearAndSelect);
    // A Ctrl+click makes the clicked cell current, select() does not
    if (currentIndex.isValid()) {
        view->selectionModel()->setCurrentIndex(currentIndex, QItemSelectionModel::NoUpdate);
    }
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// SetSelectionHandler
// ---------------------------------------------------------------------------

bool SetSelectionHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    return selectionReady(ctx, *outcome);
}

ActionOutcome SetSelectionHandler::perform(const ActionContext &ctx) noexcept
{
    const auto ranges = cellRanges(ctx.params);
    const auto current = readViewCellRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, ranges, current](ActionOutcome &inner) {
            auto *view = qobject_cast<QAbstractItemView *>(liveTarget.get());
            if (view == nullptr) {
                // isReady() has checked the class
                inner.setTargetGone();
                return;
            }
            selectWidgetCells(view, ranges, current, inner);
        });
}

// ---------------------------------------------------------------------------
// ClearSelectionHandler
// ---------------------------------------------------------------------------

bool ClearSelectionHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    if (!requireClass(target, kSelectionClasses, *outcome)) {
        return false;
    }
    if (qobject_cast<const QAbstractItemView *>(target)->selectionModel() == nullptr) {
        outcome->diagnostic = QStringLiteral("the view has no model");
        return false;
    }
    return true;
}

ActionOutcome ClearSelectionHandler::perform(const ActionContext &ctx) noexcept
{
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget](ActionOutcome &inner) {
            auto *view = qobject_cast<QAbstractItemView *>(liveTarget.get());
            if (view == nullptr) {
                inner.setTargetGone();
                return;
            }
            auto *selectionModel = view->selectionModel();
            if (selectionModel == nullptr) {
                // The model was there at the readiness check and is gone now
                inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                inner.diagnostic = QStringLiteral("the view has no model");
                return;
            }
            // TODO: click an empty spot of the view, as a person does, where
            // there is one
            selectionModel->clearSelection();
        });
}
} // namespace qtiva::agent::playback::handlers
