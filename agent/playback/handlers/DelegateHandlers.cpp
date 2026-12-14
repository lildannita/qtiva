#include "DelegateHandlers.hpp"

#include <QAbstractItemView>
#include <QObject>
#include <QQuickItem>
#include <QWidget>

#include "class_check.hpp"
#include "view_cell.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/mouse_gesture.hpp"

namespace {
using namespace qtiva::agent::playback;
using namespace qtiva::agent::playback::handlers;

constexpr auto kDelegateClasses = {
    "QAbstractItemView",
    "QQuickItemView",
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    // Qt 5 TableView has no API to find or show a cell
    "QQuickTableView",
#endif
};

bool delegateReady(const ActionContext &ctx, ActionOutcome &outcome) noexcept
{
    // Called on the dispatcher's GUI step right after it set the target
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kDelegateClasses, outcome)) {
        return false;
    }
    // A cell that is not there yet leaves only a diagnostic: the dispatcher
    // keeps waiting and reports it on timeout
    const auto request = readViewCellRequest(ctx.params);
    if (const auto *view = qobject_cast<const QAbstractItemView *>(target)) {
        return findViewCell(view, request, outcome).isValid();
    }
    const auto *view = qobject_cast<const QQuickItem *>(target);
    Q_ASSERT_X(view != nullptr, "delegateReady", "a delegate class that is not a QQuickItem");
    return quickViewCellExists(view, request, outcome);
}

void clickWidgetCell(QAbstractItemView *view, const ViewCellRequest &request, bool isDouble,
                     ActionOutcome &inner) noexcept
{
    const auto point = showViewCell(view, request, inner);
    if (!point.has_value()) {
        return;
    }
    gestures::mouseClickNow(view->viewport(), Qt::LeftButton, Qt::NoModifier, *point, isDouble,
                            inner);
}

void clickQuickCell(QQuickItem *view, const ViewCellRequest &request, bool isDouble,
                    ActionOutcome &inner) noexcept
{
    const auto point = showQuickViewCell(view, request, inner);
    if (!point.has_value()) {
        return;
    }
    // Goes through the window, so the click lands on whatever is on top
    // at that point, the delegate or a control inside it
    gestures::mouseClickNow(view, Qt::LeftButton, Qt::NoModifier, point->toPoint(), isDouble,
                            inner);
}

ActionOutcome performDelegateClick(const ActionContext &ctx, bool isDouble) noexcept
{
    const auto request = readViewCellRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, request, isDouble](ActionOutcome &inner) {
            auto *target = liveTarget.get();
            if (target == nullptr) {
                inner.setTargetGone();
                return;
            }
            // isReady() has checked the class
            if (auto *view = qobject_cast<QAbstractItemView *>(target)) {
                clickWidgetCell(view, request, isDouble, inner);
                return;
            }
            auto *view = qobject_cast<QQuickItem *>(target);
            Q_ASSERT_X(view != nullptr, "performDelegateClick",
                       "a delegate class that is not a QQuickItem");
            if (view == nullptr) {
                inner.errorCode = qtiva::ipc::playback::Error::InternalError;
                inner.diagnostic = QStringLiteral("the target is neither a widget nor a QML view");
                return;
            }
            clickQuickCell(view, request, isDouble, inner);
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
