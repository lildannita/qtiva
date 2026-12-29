#pragma once

#include <initializer_list>
#include "ActionHandler.hpp"

QT_BEGIN_NAMESPACE
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::playback::handlers {
using ClassList = std::initializer_list<const char *>;

/// Verifies that `target` is non-null and inherits at least one of the
/// listed classes. Returns true if the target passes.
bool requireClass(QObject *target, ClassList classes, ActionOutcome &outcome) noexcept;
} // namespace qtiva::agent::playback::handlers
