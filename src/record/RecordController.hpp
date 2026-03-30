#pragma once

#include <QDialog>

#include "cpp/Session.hpp"
#include "cpp/RecordData.hpp"

QT_BEGIN_NAMESPACE
class QButtonGroup;
class QFrame;
class QStackedWidget;
class QToolButton;
QT_END_NAMESPACE

namespace qtiva::record {
class CommentsPanel;
class RecordController : public QDialog {
    Q_OBJECT
public:
    explicit RecordController(core::Session session, QWidget *parent = nullptr) noexcept;

private slots:
    void onPanelButtonToggled(int id, bool checked) noexcept;
    void onCompleteClicked() noexcept;
    void onCancelClicked() noexcept;
    void onVerificationDataReceived(const QString &instanceId, const QJsonObject &data) noexcept;

private:
    core::Session session_;
    core::RecordData recordData_;

    CommentsPanel *commentsPanel_ = nullptr;

    QButtonGroup *panelGroup_ = nullptr;
    QWidget *panelWidget_ = nullptr;
    QStackedWidget *panelStack_ = nullptr;
};
} // namespace qtiva::record
