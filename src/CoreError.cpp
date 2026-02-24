#include "cpp/CoreError.hpp"

#include <QCoreApplication>
#include "cpp/CoreErrorType.hpp"

namespace qv_core {
QString CoreError::display() const noexcept
{
    qWarning("qtiva error: %s", qPrintable(this->to_string()));
    switch (err_type()) {
    case CoreErrorType::PathNotFound:
        return QCoreApplication::translate("CoreError", "Путь не найден: %1")
            .arg(err_description());
    case CoreErrorType::MappingInvalidPath:
        return QCoreApplication::translate("CoreError", "Некорректный путь в маппинге: %1")
            .arg(err_description());
    case CoreErrorType::Unknown:
    default:
        return QCoreApplication::translate("CoreError", "Неизвестная ошибка: %1")
            .arg(err_description());
    }
}
} // namespace qv_core
