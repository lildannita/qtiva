#include "ApplicationsPanel.hpp"

#include <QAbstractItemModel>
#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "app/AppInstance.hpp"
#include "app/AppManager.hpp"
#include "record/RunningAppRow.hpp"
#include "record/Style.hpp"

Q_LOGGING_CATEGORY(lcAppsPanel, "qtiva.record.apps")

namespace {
QToolButton *initSmallButton(const QString &iconPath, const QString &tooltip,
                             QWidget *parent) noexcept
{
    auto *btn = new QToolButton(parent);
    const auto iconSize = qtiva::record::style::smallIconSize();
    btn->setIcon(QIcon(iconPath));
    btn->setIconSize(QSize(iconSize, iconSize));
    btn->setProperty("variant", "appsManageBtn");
    btn->setStyleSheet(QStringLiteral(R"(
        QToolButton[variant="appsManageBtn"] {
            padding: 0px;
        }
    )"));
    btn->setAutoRaise(true);
    btn->setToolTip(tooltip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

QToolButton *initPlatformButton(const QString &text, const QString &iconPath, bool dimmed,
                                const QString &tooltip, QWidget *parent) noexcept
{
    auto *btn = new QToolButton(parent);
    btn->setCheckable(true);
    btn->setText(text);
    btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    const auto iconSize = qtiva::record::style::smallIconSize();
    btn->setIconSize(QSize(iconSize, iconSize));
    btn->setFocusPolicy(Qt::NoFocus);

    // Render a dimmed icon for inactive Android when tools are missing
    if (dimmed) {
        const auto original = QIcon(iconPath).pixmap(iconSize, iconSize);
        QPixmap out(original.size());
        out.fill(Qt::transparent);
        QPainter p(&out);
        p.setOpacity(0.35);
        p.drawPixmap(0, 0, original);
        p.end();
        btn->setIcon(QIcon(out));
    }
    else {
        btn->setIcon(QIcon(iconPath));
    }

    if (!tooltip.isEmpty()) {
        btn->setToolTip(tooltip);
    }
    return btn;
}

QString currentPlatformIconPath() noexcept
{
#if defined(Q_OS_LINUX)
    return QStringLiteral(":/icons/linux.svg");
#elif defined(Q_OS_MACOS)
    return QStringLiteral(":/icons/macos.svg");
#elif defined(Q_OS_WIN)
    return QStringLiteral(":/icons/windows.svg");
#else
    Q_UNREACHABLE();
#endif
}

qtiva::core::Platform currentPlatform() noexcept
{
#if defined(Q_OS_LINUX)
    return qtiva::core::Platform::Linux;
#elif defined(Q_OS_MACOS)
    return qtiva::core::Platform::MacOS;
#elif defined(Q_OS_WIN)
    return qtiva::core::Platform::Windows;
#else
    Q_UNREACHABLE();
#endif
}

QString warningKey(const QString &appId, const QString &profileKey) noexcept
{
    return appId + QLatin1Char('\x1F') + profileKey;
}

QString normalizeInstanceId(QString id) noexcept
{
    Q_ASSERT(!id.isEmpty());

    // All invalid characters -> '_'
    static const QRegularExpression invalidCharsRe(QStringLiteral("[^a-zA-Z0-9_$]"));
    id.replace(invalidCharsRe, QStringLiteral("_"));

    // The first character must be [a-zA-Z_$]
    const auto first = id.front();
    const auto validFirst = (first >= u'a' && first <= u'z') || (first >= u'A' && first <= u'Z')
                            || first == u'_' || first == u'$';
    if (!validFirst) {
        id.prepend(u'_');
    }

    return id;
}

bool isValidJsIdentifier(const QString &s) noexcept
{
    if (s.isEmpty()) {
        return false;
    }
    static const QRegularExpression re(QStringLiteral("^[a-zA-Z_$][a-zA-Z0-9_$]*$"));
    return re.match(s).hasMatch();
}

} // namespace

namespace qtiva::record {
ApplicationsPanel::ApplicationsPanel(app::AppManager &appManager, core::RecordData &recordData,
                                     core::Session &session, QWidget *parent) noexcept
    : QWidget(parent)
    , appManager_(appManager)
    , recordData_(recordData)
    , session_(session)
    , catalog_(session.buildAppCatalog())
{
    // Check Android tools availability (cached for the session lifetime)
    androidToolsError_ = session_.tryToInitAndroidTools();

    const auto panelMargin = style::panelMargin();
    const auto spacing = style::formSpacing();

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(panelMargin, panelMargin, panelMargin, panelMargin);
    mainLayout->setSpacing(spacing);

    // ======== Upper section: App selection + Launch ========

    // App selection combo.
    appCombo_ = new QComboBox(this);
    for (size_t i = 0; i < catalog_.appsCount(); ++i) {
        appCombo_->addItem(catalog_.appIdAt(i));
    }
    mainLayout->addWidget(appCombo_);

    // Platform selection row
    platformButtonsWidget_ = new QWidget(this);
    platformButtonsLayout_ = new QHBoxLayout(platformButtonsWidget_);
    platformButtonsLayout_->setContentsMargins(0, 0, 0, 0);
    platformButtonsLayout_->setSpacing(spacing);
    platformButtonsLayout_->addStretch(); // push buttons to left
    platformGroup_ = new QButtonGroup(this);
    platformGroup_->setExclusive(true);
    platformButtonsWidget_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    mainLayout->addWidget(platformButtonsWidget_);

    // Launch stack (page 0 = error label, page 1 = launch controls)
    launchStack_ = new QStackedWidget(this);
    launchStack_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    // Page 0: Android unavailable error label.
    androidErrorLabel_ = new QLabel(this);
    androidErrorLabel_->setAlignment(Qt::AlignCenter);
    androidErrorLabel_->setWordWrap(true);
    launchStack_->addWidget(androidErrorLabel_);

    // Page 1: Launch controls grid
    auto *launchControls = new QWidget(this);
    auto *grid = new QGridLayout(launchControls);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(spacing);

    // A1: Profile combo
    profileCombo_ = new QComboBox(launchControls);
    grid->addWidget(profileCombo_, 0, 0);

    // A2: Instance ID input
    instanceIdEdit_ = new QLineEdit(launchControls);
    instanceIdEdit_->setPlaceholderText(tr("Enter instance ID"));
    grid->addWidget(instanceIdEdit_, 1, 0);

    const auto helpIconSize = style::tinyIconSize();

    // B2: Instance ID input error icon label
    errorInstanceIdHelpIcon_ = new QLabel(launchControls);
    errorInstanceIdHelpIcon_->setFixedSize(helpIconSize, helpIconSize);
    errorInstanceIdHelpIcon_->setPixmap(
        QIcon(QStringLiteral(":/icons/warning.svg")).pixmap(helpIconSize, helpIconSize));
    errorInstanceIdHelpIcon_->setCursor(Qt::WhatsThisCursor);
    auto errorIconSizePolicy = errorInstanceIdHelpIcon_->sizePolicy();
    errorIconSizePolicy.setRetainSizeWhenHidden(true);
    errorInstanceIdHelpIcon_->setSizePolicy(std::move(errorIconSizePolicy));
    grid->addWidget(errorInstanceIdHelpIcon_, 1, 1);

    // C1+C2: Launch button
    launchButton_ = new QPushButton(tr("Launch"), launchControls);
    launchButton_->setToolTip(tr("Launch the selected application with the chosen profile"));
    launchButton_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::MinimumExpanding);
    grid->addWidget(launchButton_, 0, 2, 2, 1);

    // A3+B3+C3: Warning row (static label + help icon with detailed tooltip)
    warningContainer_ = new QWidget(launchControls);
    auto *warningLayout = new QHBoxLayout(warningContainer_);
    warningLayout->setContentsMargins(0, 0, 0, 0);
    warningLayout->setSpacing(style::compactSpacing());

    warningLabel_ = new QLabel(tr("Previous launch with this profile failed"), warningContainer_);
    warningLabel_->setStyleSheet(
        QStringLiteral("QLabel { color: %1; }").arg(style::color::error().name()));

    warningHelpIcon_ = new QLabel(warningContainer_);
    warningHelpIcon_->setFixedSize(helpIconSize, helpIconSize);
    warningHelpIcon_->setPixmap(
        QIcon(QStringLiteral(":/icons/warning.svg")).pixmap(helpIconSize, helpIconSize));
    warningHelpIcon_->setCursor(Qt::WhatsThisCursor);
    warningLayout->addWidget(warningLabel_);
    warningLayout->addWidget(warningHelpIcon_);
    warningLayout->addStretch();

    warningContainer_->setVisible(false);
    grid->addWidget(warningContainer_, 2, 0, 1, 3);

    grid->setColumnStretch(0, 1);
    launchStack_->addWidget(launchControls);
    mainLayout->addWidget(launchStack_);

    // ======== Lower section: Running apps ========
    runningSection_ = new QWidget(this);
    runningSection_->setObjectName(QStringLiteral("runningSection"));
    runningSection_->setAttribute(Qt::WA_StyledBackground, true);
    runningSection_->setStyleSheet(QStringLiteral(R"(
        QWidget#runningSection {
            background-color: %1;
            border: 1px solid %2;
            border-radius: %3px;
        }
    )")
                                       .arg(style::color::sectionBackground().name(),
                                            style::color::border().name(),
                                            QString::number(style::scaled(0.25))));
    runningSection_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

    auto *runningSectionLayout = new QVBoxLayout(runningSection_);
    runningSectionLayout->setContentsMargins(panelMargin, panelMargin, panelMargin, panelMargin);
    runningSectionLayout->setSpacing(spacing);

    // Scrollable area for app rows
    runningScrollArea_ = new QScrollArea(runningSection_);
    runningScrollArea_->setWidgetResizable(true);
    runningScrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    runningScrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    runningScrollArea_->setFixedHeight(style::fixedPanelHeight());
    runningScrollArea_->setFrameShape(QFrame::NoFrame);
    runningScrollArea_->setStyleSheet(QStringLiteral(
        "QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }"));

    auto *rowsContainer = new QWidget(runningScrollArea_);
    runningRowsLayout_ = new QVBoxLayout(rowsContainer);
    runningRowsLayout_->setContentsMargins(0, 0, 0, 0);
    runningRowsLayout_->setSpacing(0);
    runningRowsLayout_->addStretch(); // keep rows packed at top
    runningScrollArea_->setWidget(rowsContainer);
    runningSectionLayout->addWidget(runningScrollArea_);

    // Bottom buttons row
    pauseAllButton_ = initSmallButton(QStringLiteral(":/icons/pause_all.svg"),
                                      tr("Pause recording for all applications"), runningSection_);
    resumeAllButton_
        = initSmallButton(QStringLiteral(":/icons/play_all.svg"),
                          tr("Resume recording for all applications"), runningSection_);
    closeAllButton_ = initSmallButton(QStringLiteral(":/icons/close_all.svg"),
                                      tr("Close all running applications"), runningSection_);
    auto *bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(spacing);
    bottomRow->addWidget(pauseAllButton_);
    bottomRow->addWidget(resumeAllButton_);
    bottomRow->addStretch();
    bottomRow->addWidget(closeAllButton_);

    runningSectionLayout->addLayout(bottomRow);
    runningSection_->setVisible(false);
    mainLayout->addWidget(runningSection_);

    // ======== Connections ========
    connect(platformGroup_, &QButtonGroup::idToggled, this, [this](int id, bool checked) {
        Q_UNUSED(id)
        if (!checked) {
            return; // only react to the newly checked button
        }
        updateLaunchControls();
    });
    connect(pauseAllButton_, &QToolButton::clicked, this,
            [this] { onPauseOrResumeAllClicked(false); });
    connect(resumeAllButton_, &QToolButton::clicked, this,
            [this] { onPauseOrResumeAllClicked(true); });
    connect(closeAllButton_, &QToolButton::clicked, this, &ApplicationsPanel::onCloseAllClicked);
    connect(appCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &ApplicationsPanel::rebuildPlatformButtons);
    connect(profileCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &ApplicationsPanel::onProfileComboChanged);
    connect(instanceIdEdit_, &QLineEdit::textChanged, this, &ApplicationsPanel::validateInstanceId);
    connect(launchButton_, &QPushButton::clicked, this, &ApplicationsPanel::onLaunchClicked);

    // AppManager signals.
    connect(&appManager_, &app::AppManager::appLaunchStarted, this,
            &ApplicationsPanel::onAppLaunchStarted);
    connect(&appManager_, &app::AppManager::appAgentConnected, this,
            &ApplicationsPanel::onAppAgentConnected);
    connect(&appManager_, &app::AppManager::appClosed, this, &ApplicationsPanel::onAppClosed);
    connect(&appManager_, &app::AppManager::appLaunchFailed, this,
            &ApplicationsPanel::onAppLaunchFailed);

    // Initialize UI with the first app
    // TODO: выводить ошибку, если приложений нет
    if (catalog_.appsCount() > 0) {
        rebuildPlatformButtons();
    }
}

// ============================================================================
// Upper section slots
// ============================================================================

void ApplicationsPanel::onProfileComboChanged() noexcept
{
    // Regenerate instance ID when profile changes
    const auto appId = currentAppId();
    if (!appId.isEmpty()) {
        const QSignalBlocker blocker(instanceIdEdit_);
        instanceIdEdit_->setText(generateInstanceId(appId));
    }
    validateInstanceId();
    updateWarningDisplay();
}

void ApplicationsPanel::onLaunchClicked() noexcept
{
    const auto appId = currentAppId();
    assert(!appId.isEmpty());
    const auto profileKey = currentProfileKey();
    assert(!profileKey.isEmpty());
    const auto instanceId = instanceIdEdit_->text().trimmed();
    assert(!instanceId.isEmpty());
    assert(isValidJsIdentifier(instanceId));
    assert(!appManager_.isInstanceIdUsed(instanceId));

    // Clear any previous warning for this profile
    const auto wKey = warningKey(appId, profileKey);
    if (profileWarnings_.contains(wKey)) {
        profileWarnings_.remove(wKey);
        updateWarningDisplay();
        const auto idx = profileCombo_->currentIndex();
        assert(idx >= 0);
        if (idx >= 0) {
            profileCombo_->setItemData(idx, QVariant(), Qt::ForegroundRole);
        }
    }

    // Save launch info for warning lookup
    pendingLaunches_.insert(instanceId, { appId, profileKey });

    qCInfo(lcAppsPanel) << "Launching" << appId << "profile" << profileKey << "as" << instanceId;
    appManager_.launchApp(appId, profileKey, instanceId);
}

// ============================================================================
// Lower section: per-row action slots
// ============================================================================

void ApplicationsPanel::onRowPauseOrResumeClicked(const QString &instanceId, bool isResume) noexcept
{
    if (isResume) {
        appManager_.resumeApp(instanceId);
    }
    else {
        appManager_.pauseApp(instanceId);
    }

    auto *row = runningRows_.value(instanceId, nullptr);
    assert(row != nullptr);
    row->setState(isResume ? RunningAppRow::State::Running : RunningAppRow::State::Paused);

    updateBottomButtons();
}

void ApplicationsPanel::onRowCloseClicked(const QString &instanceId) noexcept
{
    auto *row = runningRows_.value(instanceId, nullptr);
    assert(row != nullptr);
    row->setState(RunningAppRow::State::Closing);
    closingInstances_.insert(instanceId);
    updateTransitionState();
    appManager_.closeApp(instanceId);
}

// ============================================================================
// Lower section: bottom button slots
// ============================================================================

void ApplicationsPanel::onPauseOrResumeAllClicked(bool isResume) noexcept
{
    const auto prevState = isResume ? RunningAppRow::State::Paused : RunningAppRow::State::Running;
    const auto newState = isResume ? RunningAppRow::State::Running : RunningAppRow::State::Paused;
    appManager_.pauseOrResumeAll(isResume);
    for (auto it = runningRows_.cbegin(), end = runningRows_.cend(); it != end; ++it) {
        auto *row = it.value();
        if (row->state() == prevState) {
            row->setState(newState);
        }
    }
    updateBottomButtons();
}

void ApplicationsPanel::onCloseAllClicked() noexcept
{
    auto reply = QMessageBox::question(this, tr("Close All Applications"),
                                       tr("Close all running applications?"),
                                       QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    for (auto it = runningRows_.cbegin(); it != runningRows_.cend(); ++it) {
        auto *row = it.value();
        if (row->state() == RunningAppRow::State::Running
            || row->state() == RunningAppRow::State::Paused) {
            row->setState(RunningAppRow::State::Closing);
            closingInstances_.insert(it.key());
        }
    }
    updateTransitionState();
    appManager_.closeAll();
}

// ============================================================================
// AppManager signal handlers
// ============================================================================

void ApplicationsPanel::onAppLaunchStarted(const QString &instanceId) noexcept
{
    launchingInstances_.insert(instanceId);

    // Create a RunningAppRow for this instance
    auto *inst = appManager_.instance(instanceId);
    assert(inst != nullptr);
    auto *row = new RunningAppRow(instanceId, inst->appId(), inst->profileKey(),
                                  inst->platformIconPath(), nullptr);
    connect(row, &RunningAppRow::pauseOrResumeClicked, this,
            &ApplicationsPanel::onRowPauseOrResumeClicked);
    connect(row, &RunningAppRow::closeClicked, this, &ApplicationsPanel::onRowCloseClicked);

    // Insert before the stretch item (which is always the last item)
    const auto stretchIdx = runningRowsLayout_->count() - 1;
    runningRowsLayout_->insertWidget(stretchIdx, row);
    runningRows_.insert(instanceId, row);

    updateRunningSection();
    updateTransitionState();
}

void ApplicationsPanel::onAppAgentConnected(const QString &instanceId) noexcept
{
    launchingInstances_.remove(instanceId);

    // Record the launch event
    auto *instance = appManager_.instance(instanceId);
    assert(instance != nullptr);
    recordData_.addEvent(core::EventType::Launch, instanceId, instance->appId(),
                         instance->profileKey());

    // Update the row to Running state
    auto *row = runningRows_.value(instanceId, nullptr);
    assert(row != nullptr);
    row->setState(RunningAppRow::State::Running);

    // Set as the active instance
    setActiveInstance(instanceId);

    // Regenerate instance ID in case the current one was just used
    const auto appId = currentAppId();
    if (!appId.isEmpty()) {
        const QSignalBlocker blocker(instanceIdEdit_);
        instanceIdEdit_->setText(generateInstanceId(appId));
        validateInstanceId();
    }

    updateTransitionState();
    updateBottomButtons();
}

void ApplicationsPanel::onAppClosed(const QString &instanceId) noexcept
{
    launchingInstances_.remove(instanceId);
    closingInstances_.remove(instanceId);
    pendingLaunches_.remove(instanceId);

    // An app that closed on its own is waited for in the script, not closed
    const auto term = appManager_.terminalState(instanceId);
    Q_ASSERT_X(term.has_value(), "ApplicationsPanel::onAppClosed",
               "a closed app has no terminal state");
    const auto closedByApp = term.has_value() && !term->closeRequested;
    recordData_.addEvent(closedByApp ? core::EventType::ClosedByApp : core::EventType::Close,
                         instanceId, QString(), QString());

    // Remove the row
    auto *row = runningRows_.value(instanceId, nullptr);
    assert(row != nullptr);
    runningRows_.remove(instanceId);
    runningRowsLayout_->removeWidget(row);
    row->deleteLater();

    // Clear active if this was the active instance
    if (activeInstanceId_ == instanceId) {
        activeInstanceId_.clear();
    }

    // The ID of the closed app is free again. An ID typed by hand stays
    const auto appId = currentAppId();
    if (!appId.isEmpty() && !instanceIdEdit_->isModified()) {
        const QSignalBlocker blocker(instanceIdEdit_);
        instanceIdEdit_->setText(generateInstanceId(appId));
    }

    updateRunningSection();
    updateTransitionState();
    updateBottomButtons();
}

void ApplicationsPanel::onAppLaunchFailed(const QString &instanceId, const QString &error) noexcept
{
    launchingInstances_.remove(instanceId);
    closingInstances_.remove(instanceId);

    // Look up which profile caused the failure and mark it with a warning
    auto it = pendingLaunches_.find(instanceId);
    if (it != pendingLaunches_.end()) {
        const auto wKey = warningKey(it->appId, it->profileKey);
        profileWarnings_.insert(wKey, error);
        pendingLaunches_.erase(it);
        updateWarningDisplay();
        updateProfileWarningColors();
    }
    else {
        pendingLaunches_.remove(instanceId);
    }

    auto *row = runningRows_.value(instanceId, nullptr);
    if (row) {
        // Remove the row, if we created it before
        runningRows_.remove(instanceId);
        runningRowsLayout_->removeWidget(row);
        row->deleteLater();
    }

    updateRunningSection();
    updateTransitionState();
    updateBottomButtons();

    auto errorStr = tr("Failed to launch '%1':\n%2").arg(instanceId, error);
    auto *parentController = this->window();
    QTimer::singleShot(0, parentController, [parentController, errorStr = std::move(errorStr)]() {
        QMessageBox::warning(parentController, tr("Launch Failed"), errorStr);
    });
}

// ============================================================================
// Upper section helpers
// ============================================================================

void ApplicationsPanel::rebuildPlatformButtons() noexcept
{
    const auto appIndex = static_cast<size_t>(appCombo_->currentIndex());
    assert(appIndex < catalog_.appsCount());
    const auto [desktopCount, androidCount] = catalog_.profilesCountFor(appIndex);

    // Remove existing buttons.
    const auto existing = platformGroup_->buttons();
    for (auto *btn : existing) {
        platformGroup_->removeButton(btn);
        platformButtonsLayout_->removeWidget(btn);
        btn->deleteLater();
    }
    platformInfos_.clear();

    // Insert Desktop / Android buttons before the trailing stretch
    const int insertIdx = platformButtonsLayout_->count() - 1;
    int buttonId = 0;
    if (desktopCount > 0) {
        auto *btn = initPlatformButton(tr("Desktop"), currentPlatformIconPath(), false, QString(),
                                       platformButtonsWidget_);
        platformGroup_->addButton(btn, buttonId);
        platformButtonsLayout_->insertWidget(insertIdx + buttonId, btn);
        platformInfos_.append(currentPlatform());
        buttonId++;
    }
    if (androidCount > 0) {
        const auto dimmed = androidToolsError_.has_value();
        const auto tip = dimmed ? androidToolsError_->display() : QString();
        auto *btn = initPlatformButton(tr("Android"), QStringLiteral(":/icons/android.svg"), dimmed,
                                       tip, platformButtonsWidget_);
        platformGroup_->addButton(btn, buttonId);
        platformButtonsLayout_->insertWidget(insertIdx + buttonId, btn);
        platformInfos_.append(core::Platform::Android);
        buttonId++;
    }

    // Check the first button (triggers toggled signal -> updateLaunchControls)
    const auto buttons = platformGroup_->buttons();
    assert(!buttons.isEmpty());
    buttons.constFirst()->setChecked(true);
}

void ApplicationsPanel::updateLaunchControls() noexcept
{
    auto *btn = platformGroup_->checkedButton();
    assert(btn != nullptr);
    const auto btnId = platformGroup_->id(btn);
    assert(btnId >= 0);
    assert(btnId < platformInfos_.size());

    const auto isAndroid = platformInfos_[btnId] == core::Platform::Android;

    // If Android is selected and tools are unavailable, show error page
    if (isAndroid && androidToolsError_.has_value()) {
        androidErrorLabel_->setText(androidToolsError_->display());
        launchStack_->setCurrentIndex(0);
        return;
    }

    // Show launch controls
    launchStack_->setCurrentIndex(1);

    // Populate profile combo
    const auto appIndex = static_cast<uintptr_t>(appCombo_->currentIndex());
    assert(appIndex < catalog_.appsCount());
    const auto [desktopCount, androidCount] = catalog_.profilesCountFor(appIndex);
    const auto profileCount = isAndroid ? androidCount : desktopCount;

    const QSignalBlocker blocker(profileCombo_);
    profileCombo_->clear();
    for (uintptr_t i = 0; i < profileCount; ++i) {
        const auto name = isAndroid ? catalog_.androidProfileAt(appIndex, i)
                                    : catalog_.desktopProfileAt(appIndex, i);
        profileCombo_->addItem(name);
    }

    // Apply warning colors to profile items
    updateProfileWarningColors();

    // Generate instance ID for the first profile
    const auto appId = currentAppId();
    if (!appId.isEmpty()) {
        const QSignalBlocker idBlocker(instanceIdEdit_);
        instanceIdEdit_->setText(generateInstanceId(appId));
    }

    validateInstanceId();
    updateWarningDisplay();
}

void ApplicationsPanel::updateWarningDisplay() noexcept
{
    const auto appId = currentAppId();
    const auto profileKey = currentProfileKey();

    if (appId.isEmpty() || profileKey.isEmpty()) {
        warningContainer_->setVisible(false);
        warningHelpIcon_->setToolTip(QString());
        return;
    }

    const auto wKey = warningKey(appId, profileKey);
    auto it = profileWarnings_.find(wKey);
    if (it != profileWarnings_.end()) {
        warningHelpIcon_->setToolTip(it->toHtmlEscaped());
        warningContainer_->setVisible(true);
    }
    else {
        warningContainer_->setVisible(false);
        warningHelpIcon_->setToolTip(QString());
    }
}

void ApplicationsPanel::updateProfileWarningColors() noexcept
{
    const auto appId = currentAppId();
    if (appId.isEmpty()) {
        return;
    }

    auto *model = profileCombo_->model();
    for (int i = 0; i < profileCombo_->count(); ++i) {
        const auto profileKey = profileCombo_->itemText(i);
        const auto wKey = warningKey(appId, profileKey);
        if (profileWarnings_.contains(wKey)) {
            model->setData(model->index(i, 0), style::color::error(), Qt::ForegroundRole);
        }
        else {
            model->setData(model->index(i, 0), QVariant(), Qt::ForegroundRole);
        }
    }
}

void ApplicationsPanel::validateInstanceId() noexcept
{
    const auto text = instanceIdEdit_->text().trimmed();

    const bool empty = text.isEmpty();
    const bool validIdentifier = !empty && isValidJsIdentifier(text);
    const bool alreadyUsed = !empty && appManager_.isInstanceIdUsed(text);

    QStringList errors;
    if (empty) {
        errors << tr("Instance ID must not be empty.");
    }
    if (!empty && !validIdentifier) {
        errors << tr("Instance ID must be a valid JavaScript identifier: start with a letter, '_' "
                     "or '$', and contain only letters, digits, '_' or '$'.");
    }
    if (!empty && alreadyUsed) {
        errors << tr("Instance ID is already in use.");
    }

    const bool valid = errors.isEmpty();

    // Set validation error property for stylesheet coloring.
    instanceIdEdit_->setProperty("validationError", !valid);
    instanceIdEdit_->style()->unpolish(instanceIdEdit_);
    instanceIdEdit_->style()->polish(instanceIdEdit_);

    errorInstanceIdHelpIcon_->setVisible(!valid);
    errorInstanceIdHelpIcon_->setToolTip(errors.join(u'\n'));

    const bool canLaunch = valid && !hasTransitioning();
    launchButton_->setEnabled(canLaunch);
}

// ============================================================================
// Lower section helpers
// ============================================================================

void ApplicationsPanel::updateRunningSection() noexcept
{
    runningSection_->setVisible(!runningRows_.isEmpty());
}

void ApplicationsPanel::updateBottomButtons() noexcept
{
    bool anyRunning = false;
    bool anyPaused = false;
    bool anyClosable = false;
    const bool transitioning = hasTransitioning();

    for (auto it = runningRows_.cbegin(); it != runningRows_.cend(); ++it) {
        const auto *row = it.value();
        switch (row->state()) {
        case RunningAppRow::State::Running:
            anyRunning = true;
            anyClosable = true;
            break;
        case RunningAppRow::State::Paused:
            anyPaused = true;
            anyClosable = true;
            break;
        default:
            break;
        }
    }

    pauseAllButton_->setEnabled(anyRunning);
    resumeAllButton_->setEnabled(anyPaused);
    closeAllButton_->setEnabled(anyClosable && !transitioning);
}

void ApplicationsPanel::updateRowCloseButtons() noexcept
{
    const bool transitioning = hasTransitioning();
    for (auto it = runningRows_.cbegin(); it != runningRows_.cend(); ++it) {
        auto *row = it.value();
        row->setButtonsEnabled(!transitioning);
    }
}

void ApplicationsPanel::setActiveInstance(const QString &instanceId) noexcept
{
    if (activeInstanceId_ == instanceId) {
        return;
    }

    // Deactivate previous
    if (!activeInstanceId_.isEmpty()) {
        auto *prevRow = runningRows_.value(activeInstanceId_, nullptr);
        assert(prevRow != nullptr);
        prevRow->setActive(false);
    }

    // Activate new
    activeInstanceId_ = instanceId;
    auto *newRow = runningRows_.value(instanceId, nullptr);
    if (newRow) {
        newRow->setActive(true);
    }
}

// ============================================================================
// Shared helpers
// ============================================================================

void ApplicationsPanel::updateTransitionState() noexcept
{
    const auto transitioning = hasTransitioning();

    // Disable launch controls while any app is in transition
    validateInstanceId();

    // Disable close buttons during transitions
    updateRowCloseButtons();
    updateBottomButtons();

    emit transitionStateChanged(transitioning);
}

QString ApplicationsPanel::currentAppId() const noexcept
{
    const auto rawIdx = appCombo_->currentIndex();
    assert(rawIdx >= 0);
    const auto index = static_cast<uintptr_t>(rawIdx);
    assert(index < catalog_.appsCount());
    return catalog_.appIdAt(index);
}

QString ApplicationsPanel::currentProfileKey() const noexcept
{
    const auto idx = profileCombo_->currentIndex();
    assert(idx >= 0);
    return profileCombo_->itemText(idx);
}

QString ApplicationsPanel::generateInstanceId(const QString &appId) const noexcept
{
    const auto baseId = normalizeInstanceId(appId);
    if (!appManager_.isInstanceIdUsed(baseId)) {
        return baseId;
    }
    for (size_t i = 1;; i++) {
        const auto candidate = QStringLiteral("%1_%2").arg(baseId).arg(i);
        if (!appManager_.isInstanceIdUsed(candidate)) {
            return candidate;
        }
    }
}
} // namespace qtiva::record