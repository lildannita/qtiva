#include "selection.hpp"

#include <QApplication>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QWidget>
#include <QWindow>

#include "utils/qt_compat.hpp"

Q_LOGGING_CATEGORY(lcVerificationSelection, "qtiva.agent.verification.selection")

namespace {
using QuickHit = std::pair<QQuickItem *, int>;

bool isStructuralQuickParentClass(const QMetaObject *meta) noexcept
{
    if (meta == nullptr) {
        return false;
    }
    return qtiva::agent::utils::metaObjectInherits(meta, "QQuickLayout")
           || qtiva::agent::utils::metaObjectInherits(meta, "QQuickBasePositioner");
}

bool isWidgetLayoutClass(const QMetaObject *meta) noexcept
{
    if (meta == nullptr) {
        return false;
    }
    const auto className = QString::fromUtf8(meta->className());
    if (isStructuralQuickParentClass(meta) || className.startsWith(QStringLiteral("QQuick"))) {
        return false;
    }
    if (qtiva::agent::utils::metaObjectInherits(meta, "QLayout")) {
        return true;
    }
    static const QRegularExpression kLayoutRegex(QStringLiteral("^Q.*Layout$"));
    return kLayoutRegex.match(className).hasMatch();
}

bool isQuickControlClass(const QMetaObject *meta) noexcept
{
    return meta != nullptr && qtiva::agent::utils::metaObjectInherits(meta, "QQuickControl");
}

bool isSemanticQuickLeafClass(const QMetaObject *meta) noexcept
{
    if (meta == nullptr) {
        return false;
    }
    return qtiva::agent::utils::metaObjectInherits(meta, "QQuickText")
           || qtiva::agent::utils::metaObjectInherits(meta, "QQuickTextInput")
           || qtiva::agent::utils::metaObjectInherits(meta, "QQuickTextEdit")
           || qtiva::agent::utils::metaObjectInherits(meta, "QQuickMouseArea");
}

bool isGenericQuickVisualClass(const QMetaObject *meta) noexcept
{
    if (meta == nullptr) {
        return false;
    }
    const auto className = QByteArray(meta->className());
    return className == "QQuickItem" || className == "QQuickRectangle";
}

QObject *visualParentObject(QObject *object) noexcept
{
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        if (auto *parentItem = item->parentItem()) {
            return parentItem;
        }
    }
    return object != nullptr ? object->parent() : nullptr;
}

bool isSelectableGuiObject(QObject *object) noexcept
{
    if (object == nullptr || isWidgetLayoutClass(object->metaObject())) {
        return false;
    }
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        return item->isVisible();
    }
    if (auto *widget = qobject_cast<QWidget *>(object)) {
        return widget->isVisible();
    }
    return false;
}

bool sameScreenGeometry(const QWidget *parent, const QWidget *child) noexcept
{
    if (parent == nullptr || child == nullptr) {
        return false;
    }
    return parent->mapToGlobal(QPoint(0, 0)) == child->mapToGlobal(QPoint(0, 0))
           && parent->width() == child->width() && parent->height() == child->height();
}

bool sameScreenGeometry(const QQuickItem *parent, const QQuickItem *child) noexcept
{
    if (parent == nullptr || child == nullptr) {
        return false;
    }
    const auto parentOrigin = parent->mapToGlobal(QPointF(0, 0));
    const auto childOrigin = child->mapToGlobal(QPointF(0, 0));
    const auto fuzzyEq = [](qreal a, qreal b) noexcept {
        return (!a || !b) ? qFuzzyIsNull(a - b) : qFuzzyCompare(a, b);
    };
    return parentOrigin == childOrigin && fuzzyEq(parent->width(), child->width())
           && fuzzyEq(parent->height(), child->height());
}

void collectQuickHits(QQuickItem *item, const QPointF &scenePos, int depth,
                      const qtiva::agent::verification::IsOverlayPredicate &isOverlay,
                      QList<QuickHit> &out) noexcept
{
    if (item == nullptr || !item->isVisible()) {
        return;
    }
    if (item->opacity() <= 0.0) {
        return;
    }
    if (isOverlay && isOverlay(item)) {
        return;
    }

    const auto localPos = item->mapFromScene(scenePos);
    if (item->boundingRect().contains(localPos)) {
        out.append({ item, depth });
    }
    const auto childItems = item->childItems();
    for (auto it = childItems.begin(), end = childItems.end(); it != end; ++it) {
        collectQuickHits(*it, scenePos, depth + 1, isOverlay, out);
    }
}

QWidget *hitTestWidget(QWidget *root, const QPoint &localPos,
                       const qtiva::agent::verification::IsOverlayPredicate &isOverlay) noexcept
{
    if (root == nullptr || !root->rect().contains(localPos)) {
        return nullptr;
    }
    const auto children = root->children();
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
        auto *childWidget = qobject_cast<QWidget *>(*it);
        if (childWidget == nullptr || !childWidget->isVisible()) {
            continue;
        }
        if (isOverlay && isOverlay(childWidget)) {
            continue;
        }
        const auto childLocal = childWidget->mapFromParent(localPos);
        if (auto *deeper = hitTestWidget(childWidget, childLocal, isOverlay)) {
            return deeper;
        }
    }
    return root;
}

QWindow *findWindowAt(const QPoint &globalPos) noexcept
{
    const auto windows = QGuiApplication::topLevelWindows();
    for (auto it = windows.rbegin(); it != windows.rend(); ++it) {
        auto *w = *it;
        if (w == nullptr || !w->isVisible()) {
            continue;
        }
        if (w->geometry().contains(globalPos)) {
            return w;
        }
    }
    return nullptr;
}

// Climb for QWidget. Walks QObject parent chain upward; among ancestors
// that are QWidgets, keeps the outermost one that is (not a flow
// container) AND (has the same screen geometry as current best).
QObject *climbSameGeometryWidget(QObject *object, QWidget *component) noexcept
{
    QObject *bestObject = object;
    QWidget *bestComponent = component;

    auto *current = component->parent();
    while (current != nullptr) {
        auto *asWidget = qobject_cast<QWidget *>(current);
        if (asWidget == nullptr) {
            break;
        }
        if (!isWidgetLayoutClass(asWidget->metaObject())
            && sameScreenGeometry(asWidget, bestComponent)) {
            bestObject = current;
            bestComponent = asWidget;
        }
        current = current->parent();
    }
    return bestObject;
}

// Climb for QQuickItem. Same shape as the widget version, plus one
// extra rule that fires BEFORE geometry comparison:
//
//   If the current best is NOT already a QQuickControl AND the ancestor
//   inherits QQuickControl (base of Button / CheckBox / ComboBox / Dial /
//   Slider / Page / Pane / ...), promote target to that Control.
//
// Rationale: a QML Button's inner content (QQuickIconLabel) has padding-
// inset geometry relative to the Button. Pure same-geom climb stops at
// the inner item. Control-promote bridges that inset.
//
// Why `!bestIsControl` guard: once promoted to a Control, any further
// outer Controls (e.g. Page containing a Button) would incorrectly
// swallow the target. The first enclosing Control is the semantic
// boundary - we stop there.
//
// Structural Qt Quick parents are not skipped here: they must remain
// visible in the escalation chain between a leaf and outer containers.
QObject *climbSameGeometryQuick(QObject *object, QQuickItem *component) noexcept
{
    QObject *bestObject = object;
    QQuickItem *bestComponent = component;

    auto *current = component->parent();
    while (current != nullptr) {
        auto *asItem = qobject_cast<QQuickItem *>(current);
        if (asItem == nullptr) {
            break;
        }
        const auto bestIsControl = isQuickControlClass(bestComponent->metaObject());
        const auto bestIsStructuralParent
            = isStructuralQuickParentClass(bestComponent->metaObject());
        const auto parentIsControl = isQuickControlClass(asItem->metaObject());
        const auto bestIsSemanticLeaf = isSemanticQuickLeafClass(bestComponent->metaObject());

        // Once we are on a real Control or on a structural parent such
        // as Column / Row / Grid / Layout, stop. Those nodes are valid
        // inspection targets in their own right; climbing further would
        // skip them and jump straight to an outer page/container.
        //
        // Text/pointer leaves also stop before automatic broadening so the
        // user can escalate intentionally via repeated clicks.
        if (bestIsControl || bestIsStructuralParent) {
            break;
        }

        if (parentIsControl) {
            if (bestIsSemanticLeaf) {
                break;
            }
            bestObject = current;
            bestComponent = asItem;
            break;
        }

        if (bestIsSemanticLeaf) {
            if (isGenericQuickVisualClass(asItem->metaObject())
                || isStructuralQuickParentClass(asItem->metaObject())) {
                break;
            }
        }

        if (sameScreenGeometry(asItem, bestComponent)) {
            bestObject = current;
            bestComponent = asItem;
            break;
        }
        current = current->parent();
    }
    return bestObject;
}
} // namespace

namespace qtiva::agent::verification {
QObject *findMostSuitableParent(QObject *object) noexcept
{
    if (object == nullptr) {
        return nullptr;
    }

    QObject *const initialObject = object;

    // Step 0: unwrap only non-visual QWidget layouts. Qt Quick structural
    // parents such as Column / Row / Grid / Layout are valid inspection
    // targets and must remain selectable. For QQuickItem we still prefer the
    // visual parent (parentItem) when unwrapping, because QObject parent can
    // be a non-visual context node; for QWidget the QObject parent is always
    // the owning widget.
    while (object != nullptr && isWidgetLayoutClass(object->metaObject())) {
        if (auto *item = qobject_cast<QQuickItem *>(object)) {
            if (auto *visualParent = item->parentItem()) {
                object = qobject_cast<QObject *>(visualParent);
                continue;
            }
        }
        object = object->parent();
    }
    if (object == nullptr) {
        return nullptr;
    }

    // Step 1: same-geometry climb
    QObject *result = object;
    if (auto *widget = qobject_cast<QWidget *>(object)) {
        result = climbSameGeometryWidget(object, widget);
    }
    else if (auto *item = qobject_cast<QQuickItem *>(object)) {
        result = climbSameGeometryQuick(object, item);
    }
    // else: non-GUI QObject - no geometry, no climbing to do

    qCDebug(lcVerificationSelection)
        << "findMostSuitableParent: hit =" << initialObject->metaObject()->className()
        << "-> result =" << result->metaObject()->className();

    return result;
}

QList<QObject *> buildSelectionCandidates(QObject *object) noexcept
{
    QList<QObject *> result;
    if (object == nullptr) {
        return result;
    }

    auto appendUnique = [&result](QObject *candidate) noexcept {
        if (candidate != nullptr && !result.contains(candidate)) {
            result.append(candidate);
        }
    };

    appendUnique(findMostSuitableParent(object));

    auto *current = visualParentObject(object);
    while (current != nullptr) {
        auto *candidate = findMostSuitableParent(current);
        if (isSelectableGuiObject(candidate)) {
            appendUnique(candidate);
        }
        current = visualParentObject(current);
    }

    return result;
}

QObject *findTargetAtGlobalPos(const QPoint &globalPos,
                               const IsOverlayPredicate &isOverlay) noexcept
{
    auto *window = findWindowAt(globalPos);
    if (window == nullptr) {
        return nullptr;
    }

    // QtQuick path
    if (auto *quickWin = qobject_cast<QQuickWindow *>(window)) {
        auto *content = quickWin->contentItem();
        if (content == nullptr) {
            return nullptr;
        }
        const QPointF scenePos = QPointF(globalPos - window->position());

        QList<QuickHit> hits;
        collectQuickHits(content, scenePos, 0, isOverlay, hits);

        // Deepest wins. On ties (same depth siblings), last in DFS =
        // topmost in QML z-order (items added later draw on top).
        QuickHit *best = nullptr;
        for (auto &h : hits) {
            if (best == nullptr || h.second >= best->second) {
                best = &h;
            }
        }

        qCDebug(lcVerificationSelection)
            << "Quick hit-test at scene" << scenePos << "candidates:" << hits.size()
            << "picked:" << (best ? best->first->metaObject()->className() : "none")
            << "depth:" << (best ? best->second : -1);
        return best ? static_cast<QObject *>(best->first) : static_cast<QObject *>(content);
    }

    // QtWidgets path: find the top-level widget whose QWindow matches
    const auto topLevelWidgets = QApplication::topLevelWidgets();
    for (auto it = topLevelWidgets.begin(), end = topLevelWidgets.end(); it != end; ++it) {
        auto *topWidget = *it;
        if (topWidget == nullptr || topWidget->windowHandle() != window) {
            continue;
        }
        const auto localPos = topWidget->mapFromGlobal(globalPos);
        if (auto *hit = hitTestWidget(topWidget, localPos, isOverlay)) {
            return hit;
        }
        return topWidget;
    }

    return nullptr;
}
} // namespace qtiva::agent::verification
