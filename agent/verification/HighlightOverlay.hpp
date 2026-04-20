#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QEvent;
class QPaintEvent;
class QPainter;
class QQuickItem;
QT_END_NAMESPACE

namespace qtiva::agent::verification {
// ============================================================================
// HighlightWidget - QWidget-based overlay
//
// Lives as a child of the TARGET'S TOP-LEVEL WINDOW (QWidget::window()),
// NOT as a child of the target widget. Position and size are recomputed
// from the target's geometry via syncGeometry on the façade.
//
// Why top-level parentage: any QLayout that the target is inside would
// otherwise try to include the overlay in its layout flow. Reparenting
// to the top-level window keeps the overlay geometrically independent.
// ============================================================================
class HighlightWidget final : public QWidget {
    Q_OBJECT
public:
    explicit HighlightWidget(QWidget *topLevelWindow) noexcept;

protected:
    void paintEvent(QPaintEvent *event) override;
};

// ============================================================================
// HighlightQuickItem - QQuickPaintedItem-based overlay
//
// Lives as a child of the target's window's contentItem (QQuickRootItem),
// NOT as a child of the target QQuickItem. Position within the scene is
// recomputed from target->mapToItem(rootItem, {0,0}) on sync.
//
// Why scene-level parentage: QQuickBasePositioner (Row/Column/Grid/Flow)
// AND QQuickLayout (RowLayout/ColumnLayout/...) mechanically reparent
// their children and position them. Making the overlay a child of a
// Column-rooted delegate would push it below the Column's real items
// instead of drawing over them. Scene-level parent has none of this
// machinery.
// ============================================================================
class HighlightQuickItem final : public QQuickPaintedItem {
    Q_OBJECT
public:
    explicit HighlightQuickItem(QQuickItem *sceneRoot) noexcept;

    void paint(QPainter *painter) override;
};

// ============================================================================
// HighlightOverlay - façade that owns the concrete overlay
// ============================================================================
class HighlightOverlay final : public QObject {
    Q_OBJECT
public:
    explicit HighlightOverlay(QObject *parent = nullptr) noexcept
        : QObject(parent)
    {
    }
    ~HighlightOverlay() noexcept override
    {
        clear();
    }

    /// Attach overlay to target. Any previously-attached overlay is cleared
    /// first, so the caller can (and should) assume "no overlay anywhere"
    /// for the moment between calling attachTo and the next sample.
    void attachTo(QObject *target) noexcept;

    /// Remove any current overlay and uninstall all event filters.
    void clear() noexcept;

    /// True if `obj` is an overlay instance or any of its descendants.
    bool isOverlayObject(const QObject *obj) const noexcept;

protected:
    /// Recomputes overlay geometry when anything in the target's ancestor
    /// chain moves or resizes.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /// Exactly *one* of these is non-null when an overlay is attached.
    QPointer<HighlightWidget> widgetOverlay_;
    QPointer<HighlightQuickItem> quickOverlay_;

    QPointer<QObject> currentTarget_;

    // Ancestors on which we install an event filter to detect geometry
    // changes. Every Move/Resize/LayoutRequest on any of these triggers
    // a re-sync.
    QList<QPointer<QObject>> watchedAncestors_;

    void syncGeometryWidget() noexcept;
    void syncGeometryQuick() noexcept;

    void installFiltersOnAncestorChain(QObject *target) noexcept;
    void removeAllAncestorFilters() noexcept;
};

} // namespace qtiva::agent::verification
