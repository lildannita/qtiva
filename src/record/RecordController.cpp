#include "RecordController.hpp"

#include <QHBoxLayout>
#include <QToolButton>
#include <QFrame>

namespace {
QFrame *initSeparator(QWidget *parent, bool isHorizontal = false) noexcept
{
    auto *separator = new QFrame(parent);
    separator->setFrameShape(isHorizontal ? QFrame::HLine : QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    return separator;
}

QToolButton *initButton(QWidget *dlg, const QString &text, const QString &iconPath,
                        bool checkable = false) noexcept
{
    auto *button = new QToolButton(dlg);
    button->setText(text);
    button->setIcon(QIcon(iconPath));
    button->setIconSize(QSize(30, 30));
    button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCheckable(checkable);
    return button;
}
} // namespace

namespace qtiva::record {
RecordController::RecordController(const QString &projectName, QWidget *parent) noexcept
    : QDialog(parent)
{
    this->setWindowTitle(QStringLiteral("%1 | qtiva").arg(projectName));
    this->setWindowFlags(Qt::CustomizeWindowHint | Qt::WindowTitleHint);
    this->setWindowIcon(QIcon(":/icons/logo.svg"));
    this->setAttribute(Qt::WA_DeleteOnClose);

    auto *appsButton = initButton(this, tr("Applications"), ":/icons/apps.svg", true);
    auto *verificationsButton
        = initButton(this, tr("Verifications"), ":/icons/verification.svg", true);
    auto *commentsButton = initButton(this, tr("Comments"), ":/icons/comment.svg", true);
    auto *playButton = initButton(this, tr("Play"), ":/icons/play.svg");
    playButton->setVisible(false);
    auto *pauseButton = initButton(this, tr("Pause"), ":/icons/pause.svg");
    auto *completeButton = initButton(this, tr("Complete"), ":/icons/complete.svg");
    auto *cancelButton = initButton(this, tr("Cancel"), ":/icons/cancel.svg");

    auto *buttons = new QWidget(this);
    auto *buttonsLayout = new QHBoxLayout(buttons);
    buttonsLayout->addWidget(appsButton);
    buttonsLayout->addWidget(verificationsButton);
    buttonsLayout->addWidget(commentsButton);
    buttonsLayout->addWidget(initSeparator(this));
    buttonsLayout->addWidget(playButton);
    buttonsLayout->addWidget(pauseButton);
    buttonsLayout->addWidget(initSeparator(this));
    buttonsLayout->addWidget(completeButton);
    buttonsLayout->addWidget(cancelButton);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->addWidget(buttons);
    this->adjustSize();
    this->layout()->setSizeConstraint(QLayout::SetFixedSize);
}
} // namespace qtiva::record
