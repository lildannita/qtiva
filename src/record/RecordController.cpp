#include "RecordController.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QCloseEvent>
#include <QLabel> // TODO: remove

#include "ipc_protocol.hpp"
#include "utils/result.hpp"
#include "utils/QtivaStackWidget.hpp"
#include "app/AppManager.hpp"
#include "app/AppInstance.hpp"
#include "record/ApplicationsPanel.hpp"
#include "record/CommentsPanel.hpp"
#include "record/Style.hpp"

namespace {
QFrame *initSeparator(QWidget *parent, bool isHorizontal = false) noexcept
{
    auto *separator = new QFrame(parent);
    separator->setFrameShape(isHorizontal ? QFrame::HLine : QFrame::VLine);
    separator->setFrameShadow(QFrame::Plain);
    return separator;
}

QToolButton *initButton(QWidget *dlg, const QString &text, const QString &iconPath,
                        bool checkable = false) noexcept
{
    auto *button = new QToolButton(dlg);
    button->setText(text);
    button->setIcon(QIcon(iconPath));
    const auto toolbarIconSize = qtiva::record::style::toolbarIconSize();
    button->setIconSize(QSize(toolbarIconSize, toolbarIconSize));
    button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCheckable(checkable);
    return button;
}
} // namespace

namespace qtiva::record {
RecordController::RecordController(core::Session session, QWidget *parent) noexcept
    : QDialog(parent)
    , session_(std::move(session))
    , appManager_(session_, this)
{
    // ======== Dialog ========
    const auto projectName = session_.projectName();
    this->setWindowTitle(QStringLiteral("%1 | qtiva").arg(projectName));
    this->setWindowFlags(Qt::CustomizeWindowHint | Qt::WindowTitleHint);
    this->setWindowIcon(QIcon(":/icons/logo.svg"));
    this->setMinimumWidth(style::dialogMinWidth());
    this->setStyleSheet(style::dialogStyleSheet());

    // // ======== AppManager ========
    connect(&appManager_, &app::AppManager::appCriticalError, this,
            [this](const QString &instanceId, const QString &error) {
                pendingClose_ = PendingClose::CriticalError;
                criticalErrorMessage_
                    = tr("'%1' encountered a critical error:\n%2").arg(instanceId, error);
                // AppManager is already shutting down all instances.
            });
    connect(&appManager_, &app::AppManager::allAppsClosed, this,
            &RecordController::onAllAppsClosed);
    connect(&appManager_, &app::AppManager::appAgentMessage, this,
            &RecordController::onAppAgentMessage);

    // ======== Buttons ========
    auto *appsButton = initButton(this, tr("Applications"), ":/icons/apps.svg", true);
    auto *verificationsButton
        = initButton(this, tr("Verifications"), ":/icons/verification.svg", true);
    auto *commentsButton = initButton(this, tr("Comments"), ":/icons/comment.svg", true);
    auto *completeButton = initButton(this, tr("Complete"), ":/icons/complete.svg");
    auto *cancelButton = initButton(this, tr("Cancel"), ":/icons/cancel.svg");
    panelGroup_ = new QButtonGroup(this); // Exclusive button group for panel switching
    panelGroup_->setExclusive(false); // Allow unchecking (to hide all panels)
    panelGroup_->addButton(appsButton, 0);
    panelGroup_->addButton(verificationsButton, 1);
    panelGroup_->addButton(commentsButton, 2);

    connect(panelGroup_, &QButtonGroup::idToggled, this, &RecordController::onPanelButtonToggled);
    connect(completeButton, &QToolButton::clicked, this, &RecordController::onCompleteClicked);
    connect(cancelButton, &QToolButton::clicked, this, &RecordController::onCancelClicked);

    auto *buttons = new QWidget(this);
    auto *buttonsLayout = new QHBoxLayout(buttons);
    buttonsLayout->setContentsMargins(0, 0, 0, 0);
    const auto spacing = style::formSpacing();
    buttonsLayout->setSpacing(spacing);
    buttonsLayout->addWidget(appsButton);
    buttonsLayout->addWidget(verificationsButton);
    buttonsLayout->addWidget(commentsButton);
    buttonsLayout->addWidget(initSeparator(this));
    buttonsLayout->addWidget(completeButton);
    buttonsLayout->addWidget(cancelButton);

    // ======== Panels ========
    panelStack_ = new utils::QtivaStackWidget(this);
    applicationsPanel_ = new ApplicationsPanel(appManager_, recordData_, session_, panelStack_);
    // TODO: Create VerificationsPanel
    auto *verificationsPlaceholder
        = new QLabel(tr("Select the Verifications tab to begin."), panelStack_);
    verificationsPlaceholder->setAlignment(Qt::AlignCenter);
    commentsPanel_ = new CommentsPanel(recordData_, panelStack_);

    panelStack_->addWidget(applicationsPanel_);
    panelStack_->addWidget(verificationsPlaceholder);
    panelStack_->addWidget(commentsPanel_);

    panelWidget_ = new QWidget(this);
    auto *panelLayout = new QVBoxLayout(panelWidget_);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    panelLayout->setSpacing(0);
    panelLayout->addWidget(initSeparator(this, true));
    panelLayout->addWidget(panelStack_);

    // Initially hide panel stack (no panel selected)
    panelWidget_->setVisible(false);

    // ======== Main ========
    auto *mainLayout = new QVBoxLayout(this);
    const auto panelMargin = style::panelMargin();
    mainLayout->setContentsMargins(panelMargin, panelMargin, panelMargin, panelMargin);
    mainLayout->setSpacing(spacing);
    mainLayout->setSizeConstraint(QLayout::SetFixedSize);

    mainLayout->addWidget(buttons);
    mainLayout->addWidget(panelWidget_);

    this->adjustSize();
}

void RecordController::onPanelButtonToggled(int id, bool checked) noexcept
{
    const auto buttons = panelGroup_->buttons();
    if (checked) {
        // Uncheck other buttons manually (non-exclusive group)
        for (auto *btn : buttons) {
            if (panelGroup_->id(btn) != id) {
                btn->setChecked(false);
            }
        }

        panelStack_->setCurrentIndex(id);
        panelWidget_->setVisible(true);
    }
    else {
        // Check if any button is still checked
        bool anyChecked = false;
        for (auto *btn : buttons) {
            if (btn->isChecked()) {
                anyChecked = true;
                break;
            }
        }
        if (!anyChecked) {
            panelWidget_->setVisible(false);
        }
    }

    this->adjustSize();
}

void RecordController::onCompleteClicked() noexcept
{
    if (pendingClose_ == PendingClose::CriticalError) {
        // Shutdown already in progress
        return;
    }

    auto reply = QMessageBox::question(
        this, tr("Complete Recording"),
        tr("Complete the recording session and close all running applications?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    pendingClose_ = PendingClose::Complete;
    appManager_.closeAll();
}

void RecordController::onCancelClicked() noexcept
{
    if (pendingClose_ == PendingClose::CriticalError) {
        // Shutdown already in progress
        return;
    }

    auto reply
        = QMessageBox::question(this, tr("Cancel Recording"),
                                tr("Cancel the recording session? All recorded data will be lost."),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    if (!appManager_.hasActiveInstances()) {
        this->reject();
        return;
    }

    pendingClose_ = PendingClose::Cancel;
    appManager_.closeAll();
}

void RecordController::onAllAppsClosed() noexcept
{
    switch (pendingClose_) {
    case PendingClose::Complete: {
        pendingClose_ = PendingClose::None;
        auto flushResult = session_.flushRecorderedData(std::move(recordData_));
        if (core::hasError(flushResult)) {
            const auto error = core::takeError(std::move(flushResult));
            auto errorStr = tr("Failed to save recorded data:\n%1\n\nThe recording session has "
                               "been terminated.")
                                .arg(error.display());
            QTimer::singleShot(0, this, [this, errorStr = std::move(errorStr)]() {
                QMessageBox::critical(this, tr("Critical Error"), errorStr);
                this->reject();
            });
        }
        else {
            this->accept();
        }
        return;
    }
    case PendingClose::Cancel: {
        pendingClose_ = PendingClose::None;
        this->reject();
        return;
    }
    case PendingClose::CriticalError: {
        pendingClose_ = PendingClose::None;
        auto errorStr
            = tr("%1\n\nThe recording session has been terminated.").arg(criticalErrorMessage_);
        QTimer::singleShot(0, this, [this, errorStr = std::move(errorStr)]() {
            QMessageBox::critical(this, tr("Critical Error"), errorStr);
            this->reject();
        });
        return;
    }
    case PendingClose::None:
        // All apps closed on their own (e.g. user closed them manually).
        // Nothing to do - session continues.
        // TODO: проверять, что список запущенных приложений очищен
        return;
    }
    Q_UNREACHABLE();
}

void RecordController::onAppAgentMessage(const QString &instanceId, const QJsonObject &msg) noexcept
{
    const auto type = msg.value(QLatin1String(ipc::key::kType)).toString();
    if (type == QLatin1String(ipc::msg::kActionRecorded)) {
        auto *inst = appManager_.instance(instanceId);
        if (inst && !inst->isPaused()) {
            recordData_.addAction(
                instanceId, msg.value(QLatin1String(ipc::key::kAction)).toString(),
                msg.value(QLatin1String(ipc::key::kTargetPath)).toString(),
                QString::fromUtf8(
                    QJsonDocument(msg.value(QLatin1String(ipc::key::kParams)).toObject())
                        .toJson(QJsonDocument::Compact)));
        }
        // Notify ApplicationsPanel to update "active" indicator
        applicationsPanel_->tryToSwitchActiveInstance(instanceId);
    }
    else if (type == QLatin1String(ipc::msg::kVerificationData)) {
        // TODO: send to verification panel (if active)
        // appManager_.clearVerificationFramesExcept(instanceId);
    }
    else if (type == QLatin1String(ipc::msg::kVerificationProperties)) {
        // TODO: update properties in verification panel
    }
    else {
        Q_UNIMPLEMENTED();
    }
}

void RecordController::closeEvent(QCloseEvent *event)
{
    // Ignore closing by standard window button
    event->ignore();
}
} // namespace qtiva::record
