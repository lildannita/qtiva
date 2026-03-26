#include "cpp/CoreError.hpp"

#include <QCoreApplication>
#include "cpp/CoreErrorType.hpp"

namespace qv_core {
QString CoreError::display() const noexcept
{
    qWarning() << qPrintable(to_string());
    switch (err_type()) {
    case CoreErrorType::ConfigEmptyPath:
        return QCoreApplication::translate("CoreError", "Config path is empty");
    case CoreErrorType::ConfigNoParentDir: {
        assert(params_count() == 1);
        return QCoreApplication::translate(
                   "CoreError", "Failed to determine parent directory for config path: %1")
            .arg(param_at(0));
    }
    // TODO: реализовать остальные
    case CoreErrorType::Unknown:
    default:
        return QCoreApplication::translate("CoreError", "Unknown error: %1").arg(message());
    }
}
} // namespace qv_core
