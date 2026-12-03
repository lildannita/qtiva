#include "DelegateHandlers.hpp"

#include <QAbstractItemView>
#include <QObject>
#include <QRect>
#include <QWidget>

#include "class_check.hpp"
#include "view_cell.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
using namespace qtiva::agent::playback;
using namespace qtiva::agent::playback::handlers;

// TODO: QML item views (ListView, GridView, TableView)
constexpr auto kDelegateClasses = { "QAbstractItemView" };

bool delegateReady(const ActionContext &ctx, ActionOutcome &outcome) noexcept
{
    // Called on the dispatcher's GUI step right after it set the target
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kDelegateClasses, outcome)) {
        return false;
    }
    const auto *view = qobject_cast<const QAbstractItemView *>(target);
    // A cell that is not there yet leaves only a diagnostic: the dispatcher
    // keeps waiting and reports it on timeout
    return findViewCell(view, readViewCellRequest(ctx.params), outcome).isValid();
}

ActionOutcome performDelegateClick(const ActionContext &ctx, bool isDouble) noexcept
{
    const auto request = readViewCellRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, request, isDouble](ActionOutcome &inner) {
            auto *view = qobject_cast<QAbstractItemView *>(liveTarget.get());
            if (view == nullptr) {
                // isReady() has checked the class, so the target is gone
                inner.setTargetGone();
                return;
            }
            const auto index = findViewCell(view, request, inner);
            if (!index.isValid()) {
                // The cell was there at the readiness check and is gone now
                if (inner.ok()) {
                    inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                }
                return;
            }
            // A person scrolls to a cell out of sight. Its parents are
            // expanded (findViewCell() demands it), so a tree expands nothing.
            view->scrollTo(index);
            auto *viewport = view->viewport();
            const auto rect = view->visualRect(index).intersected(viewport->rect());
            if (rect.isEmpty()) {
                inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                inner.diagnostic = QStringLiteral("the cell is not visible after scrolling to it");
                return;
            }
            gestures::mouseClickNow(viewport, Qt::LeftButton, Qt::NoModifier, rect.center(),
                                    isDouble, inner);
        });
}
} // namespace

namespace qtiva::agent::playback::handlers {
// ---------------------------------------------------------------------------
// DelegateClickHandler
// ---------------------------------------------------------------------------

bool DelegateClickHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    return delegateReady(ctx, *outcome);
}

ActionOutcome DelegateClickHandler::perform(const ActionContext &ctx) noexcept
{
    return performDelegateClick(ctx, false);
}

// ---------------------------------------------------------------------------
// DelegateDblClickHandler
// ---------------------------------------------------------------------------

bool DelegateDblClickHandler::isReady(const ActionContext &ctx,
                                      ActionOutcome *outcome) const noexcept
{
    return delegateReady(ctx, *outcome);
}

ActionOutcome DelegateDblClickHandler::perform(const ActionContext &ctx) noexcept
{
    return performDelegateClick(ctx, true);
}
} // namespace qtiva::agent::playback::handlers
