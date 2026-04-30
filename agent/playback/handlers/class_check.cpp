#include "class_check.hpp"

#include <QObject>
#include <QMetaObject>
#include <QStringLiteral>

namespace qtiva::agent::playback::handlers {
bool requireClass(QObject *target, std::initializer_list<const char *> classes,
                  ActionOutcome &outcome) noexcept
{
    if (target == nullptr) {
        outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
        outcome.diagnostic = QStringLiteral("null target passed to handler");
        return false;
    }

    for (const auto *cls : classes) {
        if (target->inherits(cls)) {
            return true;
        }
    }

    outcome.errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
    outcome.objectClass = QString::fromUtf8(target->metaObject()->className());
    return false;
}
} // namespace qtiva::agent::playback::handlers
