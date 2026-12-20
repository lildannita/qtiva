#pragma once

#include <QList>
#include <QObject>

QT_BEGIN_NAMESPACE
class QQuickItem;
QT_END_NAMESPACE

namespace qtiva::agent::utils {
/// A Pane or a Flickable takes a press, but a click that does not move does nothing to it
inline bool ignoresStillClick(const QObject *object) noexcept
{
    return object->inherits("QQuickPane") || object->inherits("QQuickFlickable");
}

/// The popups shown in the overlay, without the dimmers it holds too
QList<QQuickItem *> visiblePopupItems(const QQuickItem *overlay) noexcept;
} // namespace qtiva::agent::utils
