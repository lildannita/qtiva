#include "table_view_cells.hpp"

#include <QMetaObject>
#include <QQuickItem>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QQmlContext>
#include <QQmlEngine>
#include <QSize>
#include <QVariant>
#endif

namespace qtiva::agent::utils {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
namespace {
    QQuickItem *contentItem(const QQuickItem *view) noexcept
    {
        auto *content = view->property("contentItem").value<QQuickItem *>();
        Q_ASSERT_X(content != nullptr, "contentItem", "a TableView without a contentItem");
        return content;
    }

    // The model item QML creates a delegate in holds its row and column. It is
    // the context object of the context the delegate's own context hangs on.
    std::optional<QPoint> delegateCell(const QQuickItem *delegate) noexcept
    {
        auto *context = qmlContext(delegate);
        while (context != nullptr && context->contextObject() == delegate) {
            context = context->parentContext();
        }
        const auto *modelItem = context != nullptr ? context->contextObject() : nullptr;
        if (modelItem == nullptr || !modelItem->inherits("QQmlDelegateModelItem")) {
            return std::nullopt;
        }
        return QPoint(modelItem->property("column").toInt(), modelItem->property("row").toInt());
    }
} // namespace
#endif

QModelIndex treeIndexAtCell(const QQuickItem *view, const QPoint &cell) noexcept
{
    Q_ASSERT_X(isQuickTreeView(view), "treeIndexAtCell", "not a TreeView");
    auto *tree = const_cast<QQuickItem *>(view);
    QModelIndex index;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    [[maybe_unused]] const auto called = QMetaObject::invokeMethod(
        tree, "modelIndex", Q_RETURN_ARG(QModelIndex, index), Q_ARG(QPoint, cell));
    Q_ASSERT_X(called, "treeIndexAtCell", "a TreeView without modelIndex()");
#else
    // qttreeview maps an index of its flattened rows to the model
    QModelIndex viewIndex;
    [[maybe_unused]] const auto calledView
        = QMetaObject::invokeMethod(tree, "viewIndex", Q_RETURN_ARG(QModelIndex, viewIndex),
                                    Q_ARG(int, cell.x()), Q_ARG(int, cell.y()));
    Q_ASSERT_X(calledView, "treeIndexAtCell", "a TreeView without viewIndex()");
    [[maybe_unused]] const auto calledModel = QMetaObject::invokeMethod(
        tree, "mapToModel", Q_RETURN_ARG(QModelIndex, index), Q_ARG(QModelIndex, viewIndex));
    Q_ASSERT_X(calledModel, "treeIndexAtCell", "a TreeView without mapToModel()");
#endif
    return index;
}

QPoint treeCellAtIndex(const QQuickItem *view, const QModelIndex &index) noexcept
{
    Q_ASSERT_X(isQuickTreeView(view), "treeCellAtIndex", "not a TreeView");
    auto *tree = const_cast<QQuickItem *>(view);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPoint cell(-1, -1);
    [[maybe_unused]] const auto called = QMetaObject::invokeMethod(
        tree, "cellAtIndex", Q_RETURN_ARG(QPoint, cell), Q_ARG(QModelIndex, index));
    Q_ASSERT_X(called, "treeCellAtIndex", "a TreeView without cellAtIndex()");
    return cell;
#else
    // An index of the flattened rows, invalid while the node is hidden
    QModelIndex viewIndex;
    [[maybe_unused]] const auto called = QMetaObject::invokeMethod(
        tree, "mapFromModel", Q_RETURN_ARG(QModelIndex, viewIndex), Q_ARG(QModelIndex, index));
    Q_ASSERT_X(called, "treeCellAtIndex", "a TreeView without mapFromModel()");
    return viewIndex.isValid() ? QPoint(viewIndex.column(), viewIndex.row()) : QPoint(-1, -1);
#endif
}

std::optional<QPoint> tableCellAtPosition(const QQuickItem *view,
                                          const QPointF &contentPos) noexcept
{
    Q_ASSERT_X(isQuickTableView(view), "tableCellAtPosition", "not a TableView");
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPoint cell(-1, -1);
    [[maybe_unused]] const auto called
        = QMetaObject::invokeMethod(const_cast<QQuickItem *>(view), "cellAtPosition",
                                    Q_RETURN_ARG(QPoint, cell), Q_ARG(QPointF, contentPos));
    Q_ASSERT_X(called, "tableCellAtPosition", "a TableView without cellAtPosition()");
    return cell.x() >= 0 && cell.y() >= 0 ? std::optional<QPoint>(cell) : std::nullopt;
#else
    const auto *content = contentItem(view);
    if (content == nullptr) {
        return std::nullopt;
    }
    // childAt() skips invisible children, so the delegates a reusing view
    // keeps in its pool do not count
    const auto *delegate = content->childAt(contentPos.x(), contentPos.y());
    return delegate != nullptr ? delegateCell(delegate) : std::nullopt;
#endif
}

QQuickItem *tableItemAtCell(const QQuickItem *view, const QPoint &cell) noexcept
{
    Q_ASSERT_X(isQuickTableView(view), "tableItemAtCell", "not a TableView");
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QQuickItem *delegate = nullptr;
    [[maybe_unused]] const auto called
        = QMetaObject::invokeMethod(const_cast<QQuickItem *>(view), "itemAtCell",
                                    Q_RETURN_ARG(QQuickItem *, delegate), Q_ARG(QPoint, cell));
    Q_ASSERT_X(called, "tableItemAtCell", "a TableView without itemAtCell()");
    return delegate;
#else
    const auto *content = contentItem(view);
    if (content == nullptr) {
        return nullptr;
    }
    for (auto *delegate : content->childItems()) {
        if (delegate->isVisible() && delegateCell(delegate) == cell) {
            return delegate;
        }
    }
    return nullptr;
#endif
}

bool hasLoadedTableCells(const QQuickItem *view) noexcept
{
    Q_ASSERT_X(isQuickTableView(view), "hasLoadedTableCells", "not a TableView");
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return view->property("topRow").toInt() >= 0;
#else
    return !loadedTableCells(view).isNull();
#endif
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
QRect loadedTableCells(const QQuickItem *view) noexcept
{
    const auto *content = contentItem(view);
    if (content == nullptr) {
        return {};
    }
    QRect cells;
    for (const auto *delegate : content->childItems()) {
        if (!delegate->isVisible()) {
            continue;
        }
        if (const auto cell = delegateCell(delegate)) {
            cells |= QRect(*cell, QSize(1, 1));
        }
    }
    return cells;
}
#endif
} // namespace qtiva::agent::utils
