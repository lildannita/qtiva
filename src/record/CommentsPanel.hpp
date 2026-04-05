#pragma once

#include <QWidget>

#include "cpp/RecordData.hpp"

QT_BEGIN_NAMESPACE
class QCheckBox;
class QPlainTextEdit;
class QPushButton;
QT_END_NAMESPACE

namespace qtiva::record {
/// Panel for entering comments into the generated test script.
class CommentsPanel : public QWidget {
    Q_OBJECT
public:
    explicit CommentsPanel(core::RecordData &recordData, QWidget *parent = nullptr) noexcept;

private:
    core::RecordData &recordData_;
    QPlainTextEdit *commentEdit_ = nullptr;
    QCheckBox *blockCheckBox_ = nullptr;
};
} // namespace qtiva::record
