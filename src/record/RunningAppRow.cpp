#include "RunningAppRow.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QStackedWidget>
#include <QToolButton>

#include "record/Style.hpp"

namespace {
static constexpr int kSpinnerPage = 0;
static constexpr int kButtonPage = 1;

QFrame *createRowSeparator(QWidget *parent) noexcept
{
    auto *sep = new QFrame(parent);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);
    return sep;
}

QToolButton *createIconButton(const QString &iconPath, const QString &tooltip,
                              QWidget *parent) noexcept
{
    auto *btn = new QToolButton(parent);
    const auto iconSize = qtiva::record::style::tinyIconSize();
    if (!iconPath.isEmpty()) {
        btn->setIcon(QIcon(iconPath));
    }
    btn->setIconSize(QSize(iconSize, iconSize));
    btn->setProperty("variant", "appManageBtn");
    btn->setStyleSheet(QStringLiteral(R"(
        QToolButton[variant="appManageBtn"] {
            padding: 0px;
        }
    )"));
    btn->setAutoRaise(true);
    if (!tooltip.isEmpty()) {
        btn->setToolTip(tooltip);
    }
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

QLabel *createTextCell(const QString &text, const QString &fieldName, int width,
                       QWidget *parent) noexcept
{
    auto *label = new QLabel(parent);
    label->setFixedWidth(width);
    label->setAlignment(Qt::AlignCenter);
    label->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    constexpr int padding = 6;
    const auto elided = label->fontMetrics().elidedText(text, Qt::ElideRight, width - padding);
    label->setText(elided);
    label->setToolTip(
        QStringLiteral("<b>%1</b><br/>%2").arg(fieldName.toHtmlEscaped(), text.toHtmlEscaped()));
    return label;
}
} // namespace

namespace qtiva::record {
RunningAppRow::RunningAppRow(const QString &instanceId, const QString &appId,
                             const QString &profileKey, const QString &platformIconPath,
                             QWidget *parent) noexcept
    : QWidget(parent)
    , instanceId_(instanceId)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    const auto tinyIcon = style::tinyIconSize();
    const auto compact = style::compactSpacing();
    // TODO: может быть высчитывать относительно свободного пространства?
    const auto cellWidth = style::labelColumnMinWidth();
    const auto miniStackSlot = tinyIcon + compact * 2;

    // Row layout with vertical margins for separator padding
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(compact, compact * 2, compact, compact * 2);
    row->setSpacing(compact);

    // --- Active indicator (checkmark / empty space) ---
    activeIconPixmap_ = QIcon(QStringLiteral(":/icons/checkmark.svg")).pixmap(tinyIcon, tinyIcon);
    activeIcon_ = new QLabel(this);
    activeIcon_->setFixedSize(tinyIcon, tinyIcon);
    activeIcon_->setAlignment(Qt::AlignCenter);
    activeIcon_->setPixmap(QPixmap()); // initially empty
    row->addWidget(activeIcon_);
    row->addWidget(createRowSeparator(this));

    // --- Instance ID ---
    instanceIdLabel_ = createTextCell(instanceId, tr("Instance ID"), cellWidth, this);
    row->addWidget(instanceIdLabel_);
    row->addWidget(createRowSeparator(this));

    // --- App ID ---
    appIdLabel_ = createTextCell(appId, tr("App ID"), cellWidth, this);
    row->addWidget(appIdLabel_);
    row->addWidget(createRowSeparator(this));

    // --- Profile ---
    profileLabel_ = createTextCell(profileKey, tr("Profile"), cellWidth, this);
    row->addWidget(profileLabel_);
    row->addWidget(createRowSeparator(this));

    // --- Platform icon ---
    platformIconLabel_ = new QLabel(this);
    platformIconLabel_->setFixedSize(tinyIcon, tinyIcon);
    platformIconLabel_->setAlignment(Qt::AlignCenter);
    platformIconLabel_->setPixmap(QIcon(platformIconPath).pixmap(tinyIcon, tinyIcon));
    row->addWidget(platformIconLabel_);
    row->addWidget(createRowSeparator(this));

    // --- Play/Pause area ---
    playPauseStack_ = new QStackedWidget(this);
    playPauseStack_->setFixedSize(miniStackSlot, miniStackSlot);
    playPauseStack_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    // Page 0: Spinner
    playPauseSpinner_ = new QLabel(this);
    playPauseSpinner_->setAlignment(Qt::AlignCenter);
    playPauseStack_->addWidget(playPauseSpinner_);

    // Page 1: Toggle button (pause / play icon)
    playPauseButton_ = createIconButton(QString(), QString(), this);
    playPauseStack_->addWidget(playPauseButton_);
    connect(playPauseButton_, &QToolButton::clicked, this, [this] {
        if (state_ == State::Running) {
            emit pauseOrResumeClicked(instanceId_, false);
        }
        else if (state_ == State::Paused) {
            emit pauseOrResumeClicked(instanceId_, true);
        }
    });

    row->addWidget(playPauseStack_);
    row->addWidget(createRowSeparator(this));

    // --- Close area ---
    closeStack_ = new QStackedWidget(this);
    closeStack_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    closeStack_->setFixedSize(miniStackSlot, miniStackSlot);

    // Page 0: Spinner
    closeSpinner_ = new QLabel(this);
    closeSpinner_->setAlignment(Qt::AlignCenter);
    closeStack_->addWidget(closeSpinner_);

    // Page 1: Close button
    closeButton_
        = createIconButton(QStringLiteral(":/icons/cancel.svg"), tr("Close application"), this);
    closeStack_->addWidget(closeButton_);
    connect(closeButton_, &QToolButton::clicked, this, [this] { emit closeClicked(instanceId_); });

    row->addWidget(closeStack_);

    // --- Spinner setup ---
    spinnerBasePixmap_ = QIcon(QStringLiteral(":/icons/spinner.svg")).pixmap(tinyIcon, tinyIcon);
    spinnerTimer_.setInterval(100);
    connect(&spinnerTimer_, &QTimer::timeout, this, &RunningAppRow::onSpinnerTick);

    // Initial state: Launching
    setState(State::Launching);
}

void RunningAppRow::setState(State state) noexcept
{
    state_ = state;

    switch (state) {
    case State::Launching:
        playPauseStack_->setCurrentIndex(kSpinnerPage); // spinner
        closeStack_->setCurrentIndex(kButtonPage); // close button
        closeButton_->setEnabled(false);
        startSpinner();
        break;
    case State::Running:
        playPauseStack_->setCurrentIndex(kButtonPage); // toggle button
        playPauseButton_->setIcon(QIcon(QStringLiteral(":/icons/pause.svg")));
        playPauseButton_->setToolTip(tr("Pause recording"));
        playPauseButton_->setEnabled(true);
        closeStack_->setCurrentIndex(kButtonPage); // close button
        closeButton_->setEnabled(true);
        stopSpinner();
        break;
    case State::Paused:
        playPauseStack_->setCurrentIndex(kButtonPage); // toggle button
        playPauseButton_->setIcon(QIcon(QStringLiteral(":/icons/play.svg")));
        playPauseButton_->setToolTip(tr("Resume recording"));
        playPauseButton_->setEnabled(true);
        closeStack_->setCurrentIndex(kButtonPage); // close button
        closeButton_->setEnabled(true);
        stopSpinner();
        break;
    case State::Closing:
        playPauseStack_->setCurrentIndex(kButtonPage); // toggle button (disabled)
        playPauseButton_->setEnabled(false);
        closeStack_->setCurrentIndex(kSpinnerPage); // spinner
        startSpinner();
        break;
    }
}

void RunningAppRow::setActive(bool active) noexcept
{
    active_ = active;
    if (active) {
        const auto tinyIcon = style::tinyIconSize();
        activeIcon_->setPixmap(activeIconPixmap_);
    }
    else {
        activeIcon_->setPixmap(QPixmap());
    }
}

void RunningAppRow::setButtonsEnabled(bool enabled) noexcept
{
    if (state_ == State::Running || state_ == State::Paused) {
        playPauseButton_->setEnabled(enabled);
        closeButton_->setEnabled(enabled);
    }
}

void RunningAppRow::onSpinnerTick() noexcept
{
    spinnerAngle_ = (spinnerAngle_ + 30) % 360;

    QPixmap rotated(spinnerBasePixmap_.size());
    rotated.fill(Qt::transparent);
    QPainter p(&rotated);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto cx = spinnerBasePixmap_.width() / 2.0;
    const auto cy = spinnerBasePixmap_.height() / 2.0;
    p.translate(cx, cy);
    p.rotate(spinnerAngle_);
    p.translate(-cx, -cy);
    p.drawPixmap(0, 0, spinnerBasePixmap_);
    p.end();

    switch (state_) {
    case State::Launching:
        playPauseSpinner_->setPixmap(rotated);
        break;
    case State::Closing:
        closeSpinner_->setPixmap(rotated);
        break;
    case State::Running:
    case State::Paused:
        break;
    default:
        Q_UNREACHABLE();
    }
}

void RunningAppRow::startSpinner() noexcept
{
    if (!spinnerTimer_.isActive()) {
        spinnerAngle_ = 0;
        onSpinnerTick(); // Show first frame immediately
        spinnerTimer_.start();
    }
}

void RunningAppRow::stopSpinner() noexcept
{
    // Only stop if no active spinners need it
    if (state_ != State::Launching && state_ != State::Closing) {
        spinnerTimer_.stop();
    }
}
} // namespace qtiva::record
