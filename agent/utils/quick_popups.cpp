#include "quick_popups.hpp"

#include <QQuickItem>

#include <algorithm>

namespace qtiva::agent::utils {
QList<QQuickItem *> visiblePopupItems(const QQuickItem *overlay) noexcept
{
    auto items = overlay->childItems();
    items.erase(std::remove_if(items.begin(), items.end(),
                               [](const QQuickItem *item) {
                                   return !item->inherits("QQuickPopupItem") || !item->isVisible();
                               }),
                items.end());
    return items;
}
} // namespace qtiva::agent::utils
