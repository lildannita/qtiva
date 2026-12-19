#include "accessibility.hpp"

#include <QMetaObject>
#include <QObject>
#include <QVariant>

namespace {
/// Classes that participate in the element tree but either lack a visible
/// property or use it unreliably. For them the visibility check is skipped
/// and the object is considered "always visible" from accessibility's POV.
constexpr const char *kNonVisibleClasses[] = {
    "QAction",
    "QQuickAction",
    "QQuickItemView",
};

bool canObjectBeVisible(const QObject *object) noexcept
{
    if (object == nullptr) {
        return false;
    }
    for (const char *className : kNonVisibleClasses) {
        if (object->inherits(className)) {
            return false;
        }
    }
    return true;
}
} // namespace

namespace qtiva::agent::playback {
AccessibilityCheck checkAccessibility(const QObject *object) noexcept
{
    AccessibilityCheck result;
    if (object == nullptr) {
        result.hardErrorCode = qtiva::ipc::playback::Error::InternalError;
        return result;
    }

    const auto mayBeVisible = canObjectBeVisible(object);
    const auto *meta = object->metaObject();
    const auto hasVisibleProp = !mayBeVisible || meta->indexOfProperty("visible") >= 0;
    const auto hasEnabledProp = meta->indexOfProperty("enabled") >= 0;

    if (!hasVisibleProp) {
        result.hardErrorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
        result.missingProperty = QStringLiteral("visible");
        return result;
    }
    if (!hasEnabledProp) {
        result.hardErrorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
        result.missingProperty = QStringLiteral("enabled");
        return result;
    }

    const auto visibleOk = !mayBeVisible || object->property("visible").toBool();
    const auto enabledOk = object->property("enabled").toBool();
    result.accessible = visibleOk && enabledOk;

    return result;
}
} // namespace qtiva::agent::playback
