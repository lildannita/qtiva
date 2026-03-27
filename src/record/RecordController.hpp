#pragma once

#include <QDialog>

namespace qtiva::record {
class RecordController : public QDialog {
    Q_OBJECT
public:
    explicit RecordController(QWidget *parent = nullptr) noexcept;
};
} // namespace qtiva::record
