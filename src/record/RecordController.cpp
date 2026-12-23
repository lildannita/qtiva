#include "RecordController.hpp"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QCloseEvent>

#include "common/ipc_protocol.hpp"
#include "utils/result.hpp"
#include "utils/user_log.hpp"
#include "utils/QtivaStackWidget.hpp"
#include "app/AppManager.hpp"
#include "app/AppInstance.hpp"
#include "record/ApplicationsPanel.hpp"
#include "record/VerificationsPanel.hpp"
#include "record/CommentsPanel.hpp"
#include "record/Style.hpp"

namespace {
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
    this->setFixedWidth(style::dialogMinWidth());
    this->setStyleSheet(style::dialogStyleSheet());

    connect(this, &QDialog::finished, this, [this]() {
        const auto keptTmpDir = session_.keptTmpDir();
        if (keptTmpDir.has_value()) {
            utils::log::info(tr("Temporary directories are kept: %1").arg(*keptTmpDir));
        }
    });

    // ======== AppManager ========
    connect(&appManager_, &app::AppManager::appCriticalError, this,
            [this](const QString &instanceId, const QString &error) {
                pendingClose_ = PendingClose::CriticalError;
                criticalErrorMessage_
                    = tr("'%1' encountered a critical error:\n%2").arg(instanceId, error);
                // AppManager is already shutting down all instances
            });
    connect(&appManager_, &app::AppManager::allAppsClosed, this,
            &RecordController::onAllAppsClosed);
    connect(&appManager_, &app::AppManager::appAgentMessage, this,
            &RecordController::onAppAgentMessage);
    connect(&appManager_, &app::AppManager::appClosed, this, [this](const QString &instanceId) {
        if (verificationSourceInstanceId_ == instanceId) {
            verificationSourceInstanceId_.clear();
            verificationsPanel_->reset();
        }
    });

    // ======== Buttons ========
    auto *appsButton = initButton(this, tr("Applications"), ":/icons/apps.svg", true);
    verificationsButton_ = initButton(this, tr("Verifications"), ":/icons/verification.svg", true);
    commentsButton_ = initButton(this, tr("Comments"), ":/icons/comment.svg", true);
    completeButton_ = initButton(this, tr("Complete"), ":/icons/complete.svg");
    auto *cancelButton = initButton(this, tr("Cancel"), ":/icons/cancel.svg");
    panelGroup_ = new QButtonGroup(this); // Exclusive button group for panel switching
    panelGroup_->setExclusive(false); // Allow unchecking (to hide all panels)
    panelGroup_->addButton(appsButton, 0);
    panelGroup_->addButton(verificationsButton_, 1);
    panelGroup_->addButton(commentsButton_, 2);

    connect(panelGroup_, &QButtonGroup::idToggled, this, &RecordController::onPanelButtonToggled);
    connect(completeButton_, &QToolButton::clicked, this, &RecordController::onCompleteClicked);
    connect(cancelButton, &QToolButton::clicked, this, &RecordController::onCancelClicked);

    auto *buttons = new QWidget(this);
    auto *buttonsLayout = new QHBoxLayout(buttons);
    buttonsLayout->setContentsMargins(0, 0, 0, 0);
    const auto spacing = style::formSpacing();
    buttonsLayout->setSpacing(spacing);
    buttonsLayout->addWidget(appsButton);
    buttonsLayout->addWidget(verificationsButton_);
    buttonsLayout->addWidget(commentsButton_);
    buttonsLayout->addWidget(style::initSeparator(this));
    buttonsLayout->addWidget(completeButton_);
    buttonsLayout->addWidget(cancelButton);

    // ======== Panels ========
    panelStack_ = new utils::QtivaStackWidget(this);

    applicationsPanel_ = new ApplicationsPanel(appManager_, recordData_, session_, panelStack_);
    connect(applicationsPanel_, &ApplicationsPanel::transitionStateChanged, this,
            [this](bool hasTransitioning) {
                verificationsButton_->setEnabled(!hasTransitioning);
                commentsButton_->setEnabled(!hasTransitioning);
                completeButton_->setEnabled(!hasTransitioning);
            });
    panelStack_->addWidget(applicationsPanel_);

    verificationsPanel_ = new VerificationsPanel(appManager_, recordData_, panelStack_);
    panelStack_->addWidget(verificationsPanel_);

    commentsPanel_ = new CommentsPanel(recordData_, panelStack_);
    panelStack_->addWidget(commentsPanel_);

    panelWidget_ = new QWidget(this);
    auto *panelLayout = new QVBoxLayout(panelWidget_);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    panelLayout->setSpacing(0);
    panelLayout->addWidget(style::initSeparator(this, true));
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
    const auto wasVerificationActive = verificationModeActive_;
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

        // Track verification mode (index 1 = Verifications panel)
        verificationModeActive_ = (id == 1);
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

        // Track verification mode (index 1 = Verifications panel)
        if (id == 1) {
            verificationModeActive_ = false;
        }
    }

    // Send mode change to all agents when verification mode toggles.
    if (verificationModeActive_ != wasVerificationActive) {
        const auto modeMsg
            = QJsonObject{ { QLatin1String(ipc::key::kType), QLatin1String(ipc::msg::kSetMode) },
                           { QLatin1String(ipc::key::kMode),
                             QLatin1String(verificationModeActive_ ? ipc::mode::kVerification
                                                                   : ipc::mode::kRecord) } };
        appManager_.broadcastMessage(modeMsg, std::nullopt);
        if (!verificationModeActive_) {
            verificationSourceInstanceId_.clear();
            verificationsPanel_->reset();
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

    if (applicationsPanel_ && applicationsPanel_->hasTransitioning()) {
        // Should not happen since button is disabled, but safety check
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
            auto refreshResult = session_.refreshEditorIds();
            if (core::hasError(refreshResult)) {
                const auto error = core::takeError(std::move(refreshResult));
                utils::log::info(tr("Warning: the recording is saved, but ids for the editor are "
                                    "not updated: %1")
                                     .arg(error.display()));
            }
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
        if (verificationModeActive_) {
            if (instanceId != verificationSourceInstanceId_) {
                const auto clearMsg
                    = QJsonObject{ { QLatin1String(ipc::key::kType),
                                     QLatin1String(ipc::msg::kClearVerification) } };
                appManager_.broadcastMessage(clearMsg, instanceId);
                verificationSourceInstanceId_ = instanceId;
            }
            verificationsPanel_->setVerificationData(instanceId, msg);
        }
    }
    else if (type == QLatin1String(ipc::msg::kVerificationProperties)) {
        if (verificationModeActive_) {
            assert(instanceId == verificationSourceInstanceId_);
            if (instanceId == verificationSourceInstanceId_) {
                verificationsPanel_->updateProperties(msg);
            }
        }
    }
    else if (type == QLatin1String(ipc::msg::kCommentRecorded)) {
        recordData_.addComment(msg.value(QLatin1String(ipc::key::kComment)).toString(), false);
    }
    else {
        Q_UNIMPLEMENTED();
    }
}

void RecordController::closeEvent(QCloseEvent *event)
{
    event->ignore();
    onCancelClicked();
}
} // namespace qtiva::record
