#pragma once

#include <QLoggingCategory>

#include <functional>

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

Q_DECLARE_LOGGING_CATEGORY(lcVerification)
Q_DECLARE_LOGGING_CATEGORY(lcVerificationOverlay)

namespace qtiva::agent::verification {

// Returns true if `obj` is the highlight overlay (or one of its descendants).
// Used by hit-testing and element-tree construction to guarantee the overlay
// never leaks into data sent to the daemon and is never selected as a hit
// target by the user.
//
// The predicate is injected (rather than calling a global function) so that
// the individual modules (hit_test, element_tree_builder) can be unit-tested
// in isolation and so that the controller has a single source of truth about
// which concrete object is "the" overlay at any given moment.
using IsOverlayPredicate = std::function<bool(const QObject *)>;

} // namespace qtiva::agent::verification
