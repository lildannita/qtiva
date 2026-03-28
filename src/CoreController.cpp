#include "CoreController.hpp"

namespace qtiva {
CoreController::CoreController(core::Session session, QObject *parent) noexcept
    : QObject(parent)
    , session_(std::move(session))
{
    const auto projectName = session_.project_name();
    const auto mode = session_.mode();
    switch (mode) {
    case core::CoreLaunchMode::Record: {
        recordController_ = std::make_unique<record::RecordController>(projectName);
        recordController_->show();
        return;
    }
    case core::CoreLaunchMode::Playback: {
        return;
    }
    }
    Q_UNREACHABLE();
}
} // namespace qtiva
