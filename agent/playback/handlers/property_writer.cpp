#include "property_writer.hpp"

#include <QObject>
#include <QQmlProperty>

namespace qtiva::agent::playback::handlers {
void writeQuickProperty(QObject *target, const char *prop, const QVariant &value,
                        gestures::Inner &inner) noexcept
{
    QQmlProperty qmlProp(target, QLatin1String(prop));
    if (!qmlProp.isValid() || !qmlProp.isWritable()) {
        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        inner.diagnostic = QStringLiteral("property '%1' is not writable on the target")
                               .arg(QLatin1String(prop));
        return;
    }

    if (!qmlProp.write(value)) {
        inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        inner.diagnostic = QStringLiteral("write to property '%1' failed").arg(QLatin1String(prop));
    }
}
} // namespace qtiva::agent::playback::handlers
