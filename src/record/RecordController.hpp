#pragma once

#include <QDialog>

#include "app/AppManager.hpp"
#include "cpp/Session.hpp"
#include "cpp/RecordData.hpp"

QT_BEGIN_NAMESPACE
class QButtonGroup;
class QFrame;
class QToolButton;
QT_END_NAMESPACE

namespace qtiva::utils {
class QtivaStackWidget;
}

namespace qtiva::record {
class ApplicationsPanel;
class CommentsPanel;
class VerificationsPanel;

class RecordController : public QDialog {
    Q_OBJECT
public:
    explicit RecordController(core::Session session, QWidget *parent = nullptr) noexcept;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onPanelButtonToggled(int id, bool checked) noexcept;
    void onCompleteClicked() noexcept;
    void onCancelClicked() noexcept;
    void onAppAgentMessage(const QString &instanceId, const QJsonObject &msg) noexcept;
    void onAllAppsClosed() noexcept;

private:
    core::Session session_;
    core::RecordData recordData_;
    app::AppManager appManager_;

    enum class PendingClose { None, Complete, Cancel, CriticalError };
    PendingClose pendingClose_ = PendingClose::None;
    QString criticalErrorMessage_;
    bool verificationModeActive_ = false;
    QString verificationSourceInstanceId_;

    ApplicationsPanel *applicationsPanel_ = nullptr;
    VerificationsPanel *verificationsPanel_ = nullptr;
    CommentsPanel *commentsPanel_ = nullptr;

    QToolButton *verificationsButton_ = nullptr;
    QToolButton *commentsButton_ = nullptr;
    QToolButton *completeButton_ = nullptr;

    QButtonGroup *panelGroup_ = nullptr;
    QWidget *panelWidget_ = nullptr;
    utils::QtivaStackWidget *panelStack_ = nullptr;
};
} // namespace qtiva::record
