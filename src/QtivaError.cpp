#include "cpp/QtivaError.hpp"

#include <QCoreApplication>
#include "cpp/QtivaErrorType.hpp"

namespace qv_core {
QString QtivaError::display() const noexcept
{
    qWarning("qtiva error: %s", qPrintable(this->to_string()));
    switch (err_type()) {
    case QtivaErrorType::PathNotFound:
        return QCoreApplication::translate("QtivaError", "Путь не найден: %1")
            .arg(err_description());
    case QtivaErrorType::MappingInvalidPath:
        return QCoreApplication::translate("QtivaError", "Некорректный путь в маппинге: %1")
            .arg(err_description());
    case QtivaErrorType::Unknown:
    default:
        return QCoreApplication::translate("QtivaError", "Неизвестная ошибка: %1")
            .arg(err_description());
    }
}
} // namespace qv_core
