#include "DelegateHandlers.hpp"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QLatin1String>
#include <QMetaObject>
#include <QObject>
#include <QQuickItem>
#include <QTreeView>
#include <QUndoStack>
#include <QUndoView>
#include <QWidget>

#include <memory>
#include <optional>

#include "class_check.hpp"
#include "view_cell.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "playback/gestures/mouse_gesture.hpp"
#include "playback/gestures/scroll_gesture.hpp"

namespace {
using namespace qtiva::agent::playback;
using namespace qtiva::agent::playback::handlers;

constexpr auto kDelegateClasses = {
    "QAbstractItemView",
    "QQuickItemView",
    "QQuickPathView",
    "QQuickTableView",
};
constexpr auto kTreeNodeClasses = {
    "QTreeView",
    "QQuickTreeView",
};
constexpr auto kUndoListClasses = {
    "QUndoView",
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
        return findWidgetCell(view, request, outcome).isValid();
    }
    const auto *view = qobject_cast<const QQuickItem *>(target);
    Q_ASSERT_X(view != nullptr, "delegateReady", "a delegate class that is not a QQuickItem");
    return checkQuickCell(view, request, outcome);
}

void clickWidgetCell(QAbstractItemView *view, const ViewCellRequest &request, bool isDouble,
                     ActionOutcome &inner) noexcept
{
    const auto point = showWidgetCell(view, request, inner);
    if (!point.has_value()) {
        return;
    }
    gestures::mouseClickNow(view->viewport(), Qt::LeftButton, Qt::NoModifier, *point, isDouble,
                            inner);
}

void clickQuickCell(QQuickItem *view, const ViewCellRequest &request, bool isDouble,
                    ActionOutcome &inner) noexcept
{
    const auto point = showQuickCell(view, request, inner);
    if (!point.has_value()) {
        return;
    }
    // Goes through the window, so the click lands on whatever is on top
    // at that point, the delegate or a control inside it.
    // The Qt 5 TreeView of qttreeview (qt-extensions) ignores the click once it
    // sits further from the left of its parent than it is wide: its rowAtY()
    // hit-tests with x(). Fixed in the fork tests/3rdparty/qttreeview uses
    gestures::mouseClickNow(view, Qt::LeftButton, Qt::NoModifier, point->toPoint(), isDouble,
                            inner);
}

ActionOutcome performDelegateClick(const ActionContext &ctx, bool isDouble) noexcept
{
    const auto request = readViewCellRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    // The view shows the cell, then the areas around the view show that point of it
    auto cellPoint = std::make_shared<std::optional<QPoint>>();
    auto outcome = ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, request, cellPoint](ActionOutcome &inner) {
            auto *target = liveTarget.get();
            if (target == nullptr) {
                inner.setTargetGone();
                return;
            }
            if (auto *view = qobject_cast<QAbstractItemView *>(target)) {
                if (const auto point = showWidgetCell(view, request, inner); point.has_value()) {
                    *cellPoint = view->viewport()->mapTo(view, *point);
                }
            }
            else if (auto *view = qobject_cast<QQuickItem *>(target)) {
                if (const auto point = showQuickCell(view, request, inner); point.has_value()) {
                    *cellPoint = point->toPoint();
                }
            }
        });
    if (!outcome.ok()) {
        return outcome;
    }
    return gestures::dispatchInSight(
        ctx.guiBridge, liveTarget, *cellPoint, ctx.remainingMs(),
        [liveTarget, request, isDouble](ActionOutcome &inner) {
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

// The node of the requested row: its column 0 index, which QTreeView expands.
// An invalid index leaves a diagnostic in `outcome`.
QModelIndex findExpandableWidgetNode(const QTreeView *view, const ViewCellRequest &request,
                                     ActionOutcome &outcome) noexcept
{
    const auto cell = findWidgetCell(view, request, outcome);
    if (!cell.isValid()) {
        return {};
    }
    const auto node = cell.siblingAtColumn(0);
    // The model may not have added the children yet
    if (!view->model()->hasChildren(node)) {
        outcome.diagnostic = QStringLiteral("the node has no children");
        return {};
    }
    return node;
}

std::optional<QuickTreeNode> findExpandableQuickNode(const QQuickItem *view,
                                                     const ViewCellRequest &request,
                                                     ActionOutcome &outcome) noexcept
{
    auto node = findQuickTreeNode(view, request, outcome);
    if (!node.has_value()) {
        return std::nullopt;
    }
    // The model may not have added the children yet
    if (!node->index.model()->hasChildren(node->index)) {
        outcome.diagnostic = QStringLiteral("the node has no children");
        return std::nullopt;
    }
    return node;
}

bool treeNodeReady(const ActionContext &ctx, ActionOutcome &outcome) noexcept
{
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kTreeNodeClasses, outcome)) {
        return false;
    }
    const auto request = readViewCellRequest(ctx.params);
    if (const auto *view = qobject_cast<const QTreeView *>(target)) {
        return findExpandableWidgetNode(view, request, outcome).isValid();
    }
    const auto *view = qobject_cast<const QQuickItem *>(target);
    Q_ASSERT_X(view != nullptr, "treeNodeReady", "a tree node class that is not a QQuickItem");
    return findExpandableQuickNode(view, request, outcome).has_value();
}

void setWidgetNodeExpanded(QTreeView *view, const ViewCellRequest &request, bool expand,
                           ActionOutcome &inner) noexcept
{
    const auto node = findExpandableWidgetNode(view, request, inner);
    if (!node.isValid()) {
        // The node was there at the readiness check and is gone now
        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        return;
    }
    // TODO: click the expand indicator, as a person does, once a
    // gesture can find it for any style
    view->setExpanded(node, expand);
}

void setQuickNodeExpanded(QQuickItem *view, const ViewCellRequest &request, bool expand,
                          ActionOutcome &inner) noexcept
{
    const auto node = findExpandableQuickNode(view, request, inner);
    if (!node.has_value()) {
        // The node was there at the readiness check and is gone now
        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        return;
    }
    // TODO: tap the expand indicator of the delegate, as a person does
    const auto *method = expand ? "expand" : "collapse";
    if (!QMetaObject::invokeMethod(view, method, Q_ARG(int, node->row))) {
        Q_ASSERT_X(false, "setQuickNodeExpanded", "a TreeView without expand() or collapse()");
        inner.errorCode = qtiva::ipc::playback::Error::InternalError;
        inner.diagnostic
            = QStringLiteral("cannot call '%1' of the TreeView").arg(QLatin1String(method));
    }
}

ActionOutcome performSetExpanded(const ActionContext &ctx, bool expand) noexcept
{
    const auto request = readViewCellRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, request, expand](ActionOutcome &inner) {
            auto *target = liveTarget.get();
            if (target == nullptr) {
                inner.setTargetGone();
                return;
            }
            // isReady() has checked the class
            if (auto *view = qobject_cast<QTreeView *>(target)) {
                setWidgetNodeExpanded(view, request, expand, inner);
                return;
            }
            auto *view = qobject_cast<QQuickItem *>(target);
            Q_ASSERT_X(view != nullptr, "performSetExpanded",
                       "a tree node class that is not a QQuickItem");
            if (view != nullptr) {
                setQuickNodeExpanded(view, request, expand, inner);
                return;
            }
            inner.errorCode = qtiva::ipc::playback::Error::InternalError;
            inner.diagnostic = QStringLiteral("the target is neither a QTreeView nor a TreeView");
        });
}

// undoCommand addresses a row of the undo list as selectItem does an item:
// by kIndex, kTextMatch or both. Row 0 is the state before any command, row
// r the state after command r: the row is the index of the undo stack.
ViewCellRequest readUndoRowRequest(const QJsonObject &params) noexcept
{
    using namespace qtiva::ipc::playback;
    ViewCellRequest request;
    const auto index = params.value(QLatin1String(key::kIndex));
    if (index.isDouble()) {
        request.position = QJsonValue(index.toInt());
    }
    const auto text = params.value(QLatin1String(key::kTextMatch));
    if (text.isString()) {
        request.text = text.toString();
    }
    return request;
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

// ---------------------------------------------------------------------------
// ExpandDelegateHandler
// ---------------------------------------------------------------------------

bool ExpandDelegateHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    return treeNodeReady(ctx, *outcome);
}

ActionOutcome ExpandDelegateHandler::perform(const ActionContext &ctx) noexcept
{
    return performSetExpanded(ctx, true);
}

// ---------------------------------------------------------------------------
// CollapseDelegateHandler
// ---------------------------------------------------------------------------

bool CollapseDelegateHandler::isReady(const ActionContext &ctx,
                                      ActionOutcome *outcome) const noexcept
{
    return treeNodeReady(ctx, *outcome);
}

ActionOutcome CollapseDelegateHandler::perform(const ActionContext &ctx) noexcept
{
    return performSetExpanded(ctx, false);
}

// ---------------------------------------------------------------------------
// UndoCommandHandler
// ---------------------------------------------------------------------------

bool UndoCommandHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    // Called on the dispatcher's GUI step right after it set the target
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kUndoListClasses, *outcome)) {
        return false;
    }
    const auto request = readUndoRowRequest(ctx.params);
    if (request.position.has_value() && request.position->toInt() < 0) {
        outcome->errorCode = qtiva::ipc::playback::Error::ActionFailed;
        outcome->diagnostic
            = QStringLiteral("row %1 of the undo list is negative").arg(request.position->toInt());
        return false;
    }
    const auto *view = qobject_cast<const QUndoView *>(target);
    // A QUndoView over a QUndoGroup shows no stack until one is active
    if (view->stack() == nullptr) {
        outcome->diagnostic = QStringLiteral("the view shows no undo stack");
        return false;
    }
    return findWidgetCell(view, request, *outcome).isValid();
}

ActionOutcome UndoCommandHandler::perform(const ActionContext &ctx) noexcept
{
    const auto request = readUndoRowRequest(ctx.params);
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, request](ActionOutcome &inner) {
            // isReady() has checked the class
            auto *view = qobject_cast<QUndoView *>(liveTarget.get());
            if (view == nullptr) {
                inner.setTargetGone();
                return;
            }
            const auto row = findWidgetCell(view, request, inner).row();
            if (row < 0) {
                // The row was there at the readiness check and is gone now
                if (inner.ok()) {
                    inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                }
                return;
            }
            // A person clicks the row and the view moves the stack there. A
            // click that did not reach the row leaves the stack where it was.
            clickWidgetCell(view, request, false, inner);
            if (!inner.ok()) {
                return;
            }
            const auto *stack = view->stack();
            if (stack == nullptr) {
                inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                inner.diagnostic = QStringLiteral("the view shows no undo stack after the click");
                return;
            }
            if (stack->index() != row) {
                inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                inner.diagnostic
                    = QStringLiteral("the undo stack is at %1 after the click, expected %2")
                          .arg(stack->index())
                          .arg(row);
            }
        });
}
} // namespace qtiva::agent::playback::handlers
