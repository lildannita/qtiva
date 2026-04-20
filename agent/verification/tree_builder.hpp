#pragma once

#include <QJsonArray>
#include "selection.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::verification {
/// Build the element tree for the control's verification panel.
/// Output format - a flat QJsonArray of objects, BFS-ordered, where each element is:
///   {
///     "path":         <ObjectPath string>,
///     "object_name":  <QObject::objectName>,
///     "class_name":   <corrected QMetaObject::className>,
///     "address":      <"0x..."-prefixed pointer as hex>,
///     "parent_index": <index of parent within this same array, or -1 for root>
///   }
QJsonArray buildElementTree(QObject *root, const IsOverlayPredicate &isOverlay) noexcept;

/// Serialize a raw pointer to a "0x..."-prefixed lowercase hex string.
QString addressToString(const QObject *obj) noexcept;
} // namespace qtiva::agent::verification
