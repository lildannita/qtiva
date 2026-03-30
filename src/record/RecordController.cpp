#include "RecordController.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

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
{
    const auto projectName = session_.project_name();
    this->setWindowTitle(QStringLiteral("%1 | qtiva").arg(projectName));
    this->setWindowFlags(Qt::CustomizeWindowHint | Qt::WindowTitleHint);
    this->setWindowIcon(QIcon(":/icons/logo.svg"));
    this->setMinimumWidth(style::dialogMinWidth());
    this->setStyleSheet(style::dialogStyleSheet());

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
    panelStack_ = new QStackedWidget(this);
    commentsPanel_ = new CommentsPanel(panelStack_);

    connect(
        commentsPanel_, &CommentsPanel::newComment, this,
        [this](const QString &comment, bool isBlock) { recordData_.addComment(comment, isBlock); });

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
    if (checked) {
        // Uncheck other buttons manually (non-exclusive group)
        for (auto *btn : panelGroup_->buttons()) {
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
        for (auto *btn : panelGroup_->buttons()) {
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
    auto reply = QMessageBox::question(
        this, tr("Complete Recording"),
        tr("Complete the recording session and close all running applications?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    this->accept();
}

void RecordController::onCancelClicked() noexcept
{
    auto reply
        = QMessageBox::question(this, tr("Cancel Recording"),
                                tr("Cancel the recording session? All recorded data will be lost."),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    this->reject();
}

void RecordController::onVerificationDataReceived(const QString &instanceId,
                                                  const QJsonObject &data) noexcept
{
    // TODO: Only update if Verifications panel is active
}
} // namespace qtiva::record
