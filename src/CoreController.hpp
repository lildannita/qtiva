#pragma once

#include <QObject>
#include <memory>

#include "cpp/Session.hpp"
#include "record/RecordController.hpp"

namespace qtiva {
class CoreController : public QObject {
    Q_OBJECT
public:
    explicit CoreController(core::Session session, QObject *parent = nullptr) noexcept;

private:
    core::Session session_;
    std::unique_ptr<record::RecordController> recordController_ = nullptr;
};
} // namespace qtiva
