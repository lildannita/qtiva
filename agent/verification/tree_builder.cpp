#include "tree_builder.hpp"

#include <QJsonObject>
#include <QMetaObject>
#include <QObject>
#include <QQueue>
#include <QQuickItem>
#include <QRegularExpression>

#include "common/ipc_protocol.hpp"
#include "utils/object_path.hpp"
#include "utils/qt_compat.hpp"

namespace {
QObjectList effectiveChildren(QObject *obj) noexcept
{
    if (obj == nullptr) {
        return {};
    }

    // TODO: maybe for QQuickItem we need to show all children?
    if (auto *quickItem = qobject_cast<QQuickItem *>(obj)) {
        QObjectList result;
        const auto visualChildren = quickItem->childItems();
        result.reserve(visualChildren.size());
        for (auto *vc : visualChildren) {
            if (vc != nullptr) {
                result.append(vc);
            }
        }
        return result;
    }

    return obj->children();
}
} // namespace

namespace qtiva::agent::verification {
QString addressToString(const QObject *obj) noexcept
{
    if (obj == nullptr) {
        return {};
    }
    return QStringLiteral("0x%1").arg(QString::number(reinterpret_cast<quintptr>(obj), 16));
}

QJsonArray buildElementTree(QObject *root, const IsOverlayPredicate &isOverlay) noexcept
{
    using namespace qtiva::ipc;

    if (root == nullptr) {
        return {};
    }
    if (isOverlay && isOverlay(root)) {
        return {};
    }

    QJsonArray result;
    QQueue<std::pair<QObject *, int>> queue;
    queue.enqueue({ root, -1 });

    while (!queue.isEmpty()) {
        const auto entry = queue.dequeue();
        if (entry.first == nullptr) {
            continue;
        }

        const auto myIndex = result.size();

        QJsonObject node;
        node.insert(QLatin1String(key::kPath), utils::objectPath(entry.first));
        node.insert(QLatin1String(key::kObjectName), entry.first->objectName());
        node.insert(QLatin1String(key::kClassName), utils::correctedClassName(entry.first));
        node.insert(QLatin1String(key::kAddress), addressToString(entry.first));
        node.insert(QLatin1String(key::kParentIndex), entry.second);
        result.append(node);

        const auto children = effectiveChildren(entry.first);
        for (auto *child : children) {
            if (child == nullptr) {
                continue;
            }
            if (isOverlay && isOverlay(child)) {
                continue;
            }
            queue.enqueue({ child, static_cast<int>(myIndex) });
        }
    }
    return result;
}
} // namespace qtiva::agent::verification
