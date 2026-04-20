#include "HighlightOverlay.hpp"

#include <QColor>
#include <QEvent>
#include <QLoggingCategory>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWidget>

Q_LOGGING_CATEGORY(lcVerificationOverlay, "qtiva.agent.verification.overlay")

namespace {
constexpr QColor kFillColor = QColor(239, 35, 60, 127);
constexpr QColor kBorderColor = QColor(217, 4, 41);
constexpr int kBorderWidthPx = 3;

QObject *visualParentOf(QObject *obj) noexcept
{
    if (obj == nullptr) {
        return nullptr;
    }
    if (auto *widget = qobject_cast<QWidget *>(obj)) {
        return widget->parentWidget();
    }
    if (auto *item = qobject_cast<QQuickItem *>(obj)) {
        return item->parentItem();
    }
    return nullptr;
}
} // namespace

namespace qtiva::agent::verification {

// ============================================================================
// HighlightWidget
// ============================================================================

HighlightWidget::HighlightWidget(QWidget *topLevelWindow) noexcept
    : QWidget(topLevelWindow)
{
    Q_ASSERT(topLevelWindow != nullptr);

    // Never intercept mouse - the AUT's widgets under us still receive
    // input normally as far as Qt is concerned
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::NoFocus);
    setAutoFillBackground(false);

    show();
    // Raise immediately - we want to be on top of everything in the top-level window
    raise();
}

void HighlightWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(rect(), kFillColor);

    QPen pen(kBorderColor, kBorderWidthPx);
    pen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    const auto inset = kBorderWidthPx / 2;
    painter.drawRect(rect().adjusted(inset, inset, -inset, -inset));
}

// ============================================================================
// HighlightQuickItem
// ============================================================================

HighlightQuickItem::HighlightQuickItem(QQuickItem *sceneRoot) noexcept
    : QQuickPaintedItem(sceneRoot)
{
    Q_ASSERT(sceneRoot != nullptr);

    // Never intercept mouse - the AUT's items under us still receive
    // input normally as far as Qt is concerned
    setAcceptedMouseButtons(Qt::NoButton);
    setAcceptHoverEvents(false);

    // High but finite z - ensures we render on top of scene contents
    setZ(1.0e6);
}

void HighlightQuickItem::paint(QPainter *painter)
{
    if (painter == nullptr) {
        return;
    }
    const auto r = boundingRect();

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(r, kFillColor);

    QPen pen(kBorderColor, kBorderWidthPx);
    pen.setJoinStyle(Qt::MiterJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    const auto inset = kBorderWidthPx / 2.0;
    painter->drawRect(r.adjusted(inset, inset, -inset, -inset));
}

// ============================================================================
// HighlightOverlay
// ============================================================================

void HighlightOverlay::attachTo(QObject *target) noexcept
{
    clear();

    if (target == nullptr) {
        return;
    }

    currentTarget_ = target;

    if (auto *widget = qobject_cast<QWidget *>(target)) {
        auto *topWindow = widget->window();
        if (topWindow == nullptr) {
            qCDebug(lcVerificationOverlay) << "attachTo: QWidget target has no window(), skipping";
            return;
        }
        auto *ov = new HighlightWidget(topWindow);
        widgetOverlay_ = ov;
        syncGeometryWidget();
    }
    else if (auto *item = qobject_cast<QQuickItem *>(target)) {
        auto *window = item->window();
        if (window == nullptr) {
            qCDebug(lcVerificationOverlay)
                << "attachTo: QQuickItem target has no window(), skipping";
            return;
        }
        auto *root = window->contentItem();
        if (root == nullptr) {
            qCDebug(lcVerificationOverlay) << "attachTo: QQuickWindow has no contentItem, skipping";
            return;
        }
        auto *ov = new HighlightQuickItem(root);
        quickOverlay_ = ov;
        syncGeometryQuick();
    }
    else {
        // Non-GUI QObject target, nothing to highlight
        qCDebug(lcVerificationOverlay)
            << "attachTo: target is neither QWidget nor QQuickItem:" << target;
        return;
    }

    installFiltersOnAncestorChain(target);
}

void HighlightOverlay::clear() noexcept
{
    removeAllAncestorFilters();
    currentTarget_.clear();

    if (widgetOverlay_) {
        widgetOverlay_->hide();
        widgetOverlay_->setParent(nullptr);
        widgetOverlay_->deleteLater();
    }
    widgetOverlay_.clear();

    if (quickOverlay_) {
        quickOverlay_->setParentItem(nullptr);
        quickOverlay_->setParent(nullptr);
        quickOverlay_->deleteLater();
    }
    quickOverlay_.clear();
}

bool HighlightOverlay::isOverlayObject(const QObject *obj) const noexcept
{
    if (obj == nullptr) {
        return false;
    }

    // Primary check: class-name prefix
    const char *className = obj->metaObject()->className();
    if (qstrncmp(className, "qtiva::agent::verification::", 28) == 0) {
        return true;
    }

    // Secondary: live-pointer parent-chain walk. Catches hypothetical
    // non-namespace descendants (e.g. private Qt helper items Qt might
    // spawn inside QQuickPaintedItem for rendering).
    const auto *widgetPtr = widgetOverlay_.data();
    const auto *quickPtr = quickOverlay_.data();
    if (widgetPtr == nullptr && quickPtr == nullptr) {
        return false;
    }
    for (const QObject *current = obj; current != nullptr; current = current->parent()) {
        if (current == widgetPtr || current == quickPtr) {
            return true;
        }
    }
    if (auto *item = qobject_cast<const QQuickItem *>(obj)) {
        for (const auto *current = item; current != nullptr; current = current->parentItem()) {
            if (current == quickPtr) {
                return true;
            }
        }
    }
    return false;
}

bool HighlightOverlay::eventFilter(QObject *watched, QEvent *event)
{
    // Any geometry-affecting event on target or any of its visible
    // ancestors can change where the target sits on screen. We re-sync
    // aggressively rather than trying to guess which events matter.
    switch (event->type()) {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::LayoutRequest:
    case QEvent::Show:
    case QEvent::ShowToParent:
    case QEvent::UpdateRequest:
        if (widgetOverlay_ != nullptr) {
            syncGeometryWidget();
        }
        else if (quickOverlay_ != nullptr) {
            syncGeometryQuick();
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void HighlightOverlay::syncGeometryWidget() noexcept
{
    if (!currentTarget_ || !widgetOverlay_) {
        return;
    }
    auto *widget = qobject_cast<QWidget *>(currentTarget_.data());
    if (widget == nullptr) {
        return;
    }
    auto *topWindow = widget->window();
    if (topWindow == nullptr) {
        return;
    }
    if (widgetOverlay_->parentWidget() != topWindow) {
        // Target moved to a different window (rare but possible for
        // re-parented dialogs). Rebuild the overlay under the new root.
        widgetOverlay_->setParent(topWindow);
    }

    const QPoint topLocal = widget->mapTo(topWindow, QPoint(0, 0));
    widgetOverlay_->setGeometry(QRect(topLocal, widget->size()));
    widgetOverlay_->raise();
    widgetOverlay_->update();
}

void HighlightOverlay::syncGeometryQuick() noexcept
{
    if (!currentTarget_ || !quickOverlay_) {
        return;
    }
    auto *item = qobject_cast<QQuickItem *>(currentTarget_.data());
    if (item == nullptr) {
        return;
    }
    auto *window = item->window();
    if (window == nullptr) {
        return;
    }
    auto *root = window->contentItem();
    if (root == nullptr) {
        return;
    }
    if (quickOverlay_->parentItem() != root) {
        quickOverlay_->setParentItem(root);
    }

    const QPointF scenePos = item->mapToItem(root, QPointF(0, 0));
    quickOverlay_->setX(scenePos.x());
    quickOverlay_->setY(scenePos.y());
    quickOverlay_->setWidth(item->width());
    quickOverlay_->setHeight(item->height());
    quickOverlay_->update();
}

void HighlightOverlay::installFiltersOnAncestorChain(QObject *target) noexcept
{
    // Install on target itself PLUS every visual ancestor up to the
    // top-level. A Move/Resize anywhere in this chain means the target
    // might have moved in screen coords, so we re-sync.
    //
    // Why not just watch the target: a target can be stationary in its
    // parent's local coordinates while the parent itself moves (e.g. a
    // scrolling container, a dialog being dragged). Only the chain walk
    // catches those cases.
    for (auto *p = target; p != nullptr; p = visualParentOf(p)) {
        watchedAncestors_.append(QPointer<QObject>(p));
        p->installEventFilter(this);
    }
}

void HighlightOverlay::removeAllAncestorFilters() noexcept
{
    for (auto &p : watchedAncestors_) {
        if (p) {
            p->removeEventFilter(this);
        }
    }
    watchedAncestors_.clear();
}
} // namespace qtiva::agent::verification
