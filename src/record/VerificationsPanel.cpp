#include "VerificationsPanel.hpp"

namespace qtiva::record {
VerificationsPanel::VerificationsPanel(app::AppManager &appManager, core::RecordData &recordData,
                                       QWidget *parent) noexcept
    : appManager_(appManager)
    , recordData_(recordData)
{
}
void VerificationsPanel::setVerificationData(const QString &instanceId,
                                             const QJsonObject &msg) noexcept
{
}
void VerificationsPanel::updateProperties(const QJsonObject &msg) noexcept
{
}
void VerificationsPanel::reset() noexcept
{
}
} // namespace qtiva::record