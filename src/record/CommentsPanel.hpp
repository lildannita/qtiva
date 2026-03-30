#pragma once

#include <QWidget>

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
    explicit CommentsPanel(QWidget *parent = nullptr) noexcept;

signals:
    void newComment(const QString &comment, bool isBlock);

private:
    QPlainTextEdit *commentEdit_ = nullptr;
    QCheckBox *blockCheckBox_ = nullptr;
};
} // namespace qtiva::record
