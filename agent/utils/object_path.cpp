#include "object_path.hpp"

#include <QMetaObject>
#include <QObject>
#include <QQuickItem>
#include <QRegularExpression>
#include <QStringList>
#include <QWidget>

namespace {
QString correctedClassName(const QObject *obj) noexcept
{
    static const QRegularExpression s_qmlRegex = QRegularExpression(QStringLiteral(
        "(?<=.)(_(QMLTYPE|QML)_\\d+)|(_QMLTYPE_\\d+_QML_\\d+)|(_QML_\\d+_QMLTYPE_\\d+)$"));
    return QString::fromUtf8(obj->metaObject()->className()).remove(s_qmlRegex);
}

std::pair<const QObject *, const QObjectList> parentInfoFor(const QObject *obj) noexcept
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

QString buildSegment(const QObject *obj, const QObject *parent, const QObjectList children) noexcept
{
    const auto objectName = obj->objectName();
    const auto className = correctedClassName(obj);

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
        else if (child->objectName().isEmpty() && correctedClassName(child) == className) {
            index++;
        }
    }

    const auto base = useObjectName ? objectName : className;
    return index == 0 ? base : QStringLiteral("%1_%2").arg(base).arg(index);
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
        auto [parent, children] = parentInfoFor(current);
        segments.prepend(buildSegment(current, parent, std::move(children)));
        current = parent;
    }
    Q_ASSERT(!segments.isEmpty());
    return segments.join(QLatin1Char('/'));
}
} // namespace qtiva::agent::utils
