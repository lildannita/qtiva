#include "object_path.hpp"

#include <QHash>
#include <QMetaObject>
#include <QObject>
#include <QQuickItem>
#include <QRegularExpression>
#include <QStringList>
#include <QStringView>
#include <QWidget>

#include "qt_compat.hpp"

namespace {
std::pair<const QObject *, QObjectList> parentInfoFor(const QObject *obj) noexcept
{
    auto classicParent = obj->parent();
    if (classicParent != nullptr) {
        return { classicParent, classicParent->children() };
    }

    // If current object - QML delegate
    if (auto quickItem = qobject_cast<const QQuickItem *>(obj)) {
        auto itemParent = quickItem->parentItem();
        if (itemParent != nullptr) {
            const auto quickItemChildren = itemParent->childItems();
            QObjectList itemChildren;
            for (auto *child : quickItemChildren) {
                itemChildren.push_back(child);
            }
            assert(itemChildren.contains(const_cast<QObject *>(obj)));
            return { qobject_cast<const QObject *>(itemParent), std::move(itemChildren) };
        }
    }
    return { nullptr, QObjectList() };
}

QString buildSegment(const QObject *obj, const QObject *parent,
                     const QObjectList &children) noexcept
{
    const auto objectName = obj->objectName();
    const auto className = qtiva::agent::utils::correctedClassName(obj);

    if (parent == nullptr) {
        return objectName.isEmpty() ? className : objectName;
    }

    // Count preceding same-category siblings that match
    size_t index = 0;
    const auto useObjectName = !objectName.isEmpty();
    for (const auto *child : children) {
        if (child == obj) {
            break;
        }
        if (useObjectName) {
            if (child->objectName() == objectName) {
                index++;
            }
        }
        else if (child->objectName().isEmpty()
                 && qtiva::agent::utils::correctedClassName(child) == className) {
            index++;
        }
    }

    const auto base = useObjectName ? objectName : className;
    return index == 0 ? base : QStringLiteral("%1_%2").arg(base).arg(index);
}

// Calls `visit(child, segment)` for every entry of `siblings`, in order,
// with the segment buildSegment() gives that entry. Stops as soon as
// `visit` returns true. One pass over the list instead of one per entry.
template <typename Visitor> void forEachSegment(const QObjectList &siblings, Visitor &&visit)
{
    QHash<QString, int> seenNames;
    QHash<QString, int> seenClasses;
    for (auto *child : siblings) {
        const auto objectName = child->objectName();
        const auto useObjectName = !objectName.isEmpty();
        const auto base
            = useObjectName ? objectName : qtiva::agent::utils::correctedClassName(child);
        auto &seen = useObjectName ? seenNames[base] : seenClasses[base];
        const auto index = seen++;
        const auto segment = index == 0 ? base : QStringLiteral("%1_%2").arg(base).arg(index);
        if (visit(child, segment)) {
            return;
        }
    }
}

using EligibilityCheck = std::function<bool(QObject *)>;

QObject *descend(QObject *node, QStringView rest, const EligibilityCheck &isEligible);

// Looks in `siblings` for the entry whose segment `rest` starts with and
// follows the path through it. `viaParentItem` marks a list of visual
// children: of those, objectPath() goes through the parent item only for
// the ones without a QObject parent (see parentInfoFor), although all of
// them count when sibling indices are assigned.
QObject *descendInto(const QObjectList &siblings, bool viaParentItem, QStringView rest,
                     const EligibilityCheck &isEligible)
{
    QObject *found = nullptr;
    forEachSegment(siblings, [&](QObject *child, const QString &segment) {
        if (viaParentItem && child->parent() != nullptr) {
            return false;
        }
        if (!rest.startsWith(segment)) {
            return false;
        }
        // The segment must end where the path does or at a separator. An
        // object name may itself contain '/', so the path is matched by
        // prefix here rather than split up front.
        const auto tail = rest.mid(segment.size());
        if (!tail.isEmpty() && tail.at(0) != QLatin1Char('/')) {
            return false;
        }
        if (!isEligible(child)) {
            return false;
        }
        found = tail.isEmpty() ? child : descend(child, tail.mid(1), isEligible);
        return found != nullptr;
    });
    return found;
}

QObject *descend(QObject *node, QStringView rest, const EligibilityCheck &isEligible)
{
    if (auto *found = descendInto(node->children(), false, rest, isEligible)) {
        return found;
    }
    if (auto *item = qobject_cast<QQuickItem *>(node)) {
        const auto childItems = item->childItems();
        QObjectList siblings;
        siblings.reserve(childItems.size());
        for (auto *childItem : childItems) {
            siblings.push_back(childItem);
        }
        return descendInto(siblings, true, rest, isEligible);
    }
    return nullptr;
}

// True if objectPath() starts at `obj`: it has neither a QObject parent
// nor (for a QQuickItem) a parent item.
bool isPathRoot(const QObject *obj) noexcept
{
    if (obj == nullptr || obj->parent() != nullptr) {
        return false;
    }
    const auto *item = qobject_cast<const QQuickItem *>(obj);
    return item == nullptr || item->parentItem() == nullptr;
}
} // namespace

namespace qtiva::agent::utils {
QString objectPath(const QObject *obj) noexcept
{
    if (obj == nullptr) {
        return QString();
    }

    QStringList segments;
    const QObject *current = obj;
    while (current != nullptr) {
        const auto [parent, children] = parentInfoFor(current);
        segments.prepend(buildSegment(current, parent, children));
        current = parent;
    }
    Q_ASSERT(!segments.isEmpty());
    return segments.join(QLatin1Char('/'));
}

QObject *objectByPath(const QString &path, const QObjectList &roots,
                      const std::function<bool(QObject *)> &isEligible) noexcept
{
    const QStringView whole(path);
    for (auto *root : roots) {
        if (!isPathRoot(root) || !isEligible(root)) {
            continue;
        }
        // A root has no sibling index, see buildSegment()
        const auto objectName = root->objectName();
        const auto segment = objectName.isEmpty() ? correctedClassName(root) : objectName;
        if (!whole.startsWith(segment)) {
            continue;
        }
        const auto tail = whole.mid(segment.size());
        if (tail.isEmpty()) {
            return root;
        }
        if (tail.at(0) != QLatin1Char('/')) {
            continue;
        }
        if (auto *found = descend(root, tail.mid(1), isEligible)) {
            return found;
        }
    }
    return nullptr;
}
} // namespace qtiva::agent::utils
