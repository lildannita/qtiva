#include "table_view_cells.hpp"

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSize>
#include <QVariant>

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

namespace qtiva::agent::utils {
std::optional<QPoint> tableCellAtPosition(const QQuickItem *view,
                                          const QPointF &contentPos) noexcept
{
    const auto *content = contentItem(view);
    if (content == nullptr) {
        return std::nullopt;
    }
    // childAt() skips invisible children, so the delegates a reusing view
    // keeps in its pool do not count
    const auto *delegate = content->childAt(contentPos.x(), contentPos.y());
    return delegate != nullptr ? delegateCell(delegate) : std::nullopt;
}

QQuickItem *tableItemAtCell(const QQuickItem *view, const QPoint &cell) noexcept
{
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
}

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
} // namespace qtiva::agent::utils
#endif
