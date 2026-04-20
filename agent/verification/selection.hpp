#pragma once

#include <QList>

QT_BEGIN_NAMESPACE
class QObject;
class QPoint;
QT_END_NAMESPACE

namespace qtiva::agent::verification {
/// Returns true if `obj` is the highlight overlay (or one of its descendants).
/// Used by hit-testing and element-tree construction to guarantee the overlay
/// never leaks into data sent to the control process.
using IsOverlayPredicate = std::function<bool(const QObject *)>;

/// Geometric hit-test by global screen coordinate.
///
/// Intentionally geometry-only: does NOT consult acceptedMouseButtons,
/// effectiveEnabled, MouseArea, TapHandler, or any other Qt event-delivery
/// predicate. This is the point - we want the item the user VISUALLY
/// clicked on, not the item Qt decides to deliver the event to.
/// Covers two scenarios Qt's own delivery misses:
///   - disabled items (Qt skips delivery to !effectiveEnabled);
///   - delegates and their parts where no child accepts mouse (Qt routes
///     to an enclosing Flickable / ListView instead of the delegate).
QObject *findTargetAtGlobalPos(const QPoint &globalPos,
                               const IsOverlayPredicate &isOverlay) noexcept;

/// Takes whatever raw hit the caller produced and promotes it to
/// a more user-meaningful ancestor.
QObject *findMostSuitableParent(QObject *object) noexcept;

/// Builds a deterministic escalation chain for repeated clicks on the
/// same raw hit. The first element is the most specific valid selection
/// target; each next element is a broader, still-meaningful ancestor.
/// This chain is used only for local repeated-click promotion.
QList<QObject *> buildSelectionCandidates(QObject *object) noexcept;
} // namespace qtiva::agent::verification
