#pragma once

#include <QMap>
#include <QSet>
#include <QVector>
#include <QWidget>
#include <QEvent>

#include "cpp/AppCatalog.hpp"
#include "cpp/CoreError.hpp"
#include "cpp/RecordData.hpp"
#include "cpp/Session.hpp"

QT_BEGIN_NAMESPACE
class QButtonGroup;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
QT_END_NAMESPACE

namespace qtiva::app {
class AppManager;
} // namespace qtiva::app

namespace qtiva::record {
class RunningAppRow;
class ApplicationsPanel : public QWidget {
    Q_OBJECT
public:
    explicit ApplicationsPanel(app::AppManager &appManager, core::RecordData &recordData,
                               core::Session &session, QWidget *parent = nullptr) noexcept;

    /// Whether any application is in a transitioning state (launching or closing).
    bool hasTransitioning() const noexcept
    {
        return !launchingInstances_.isEmpty() || !closingInstances_.isEmpty();
    }
    /// Notify the panel that an action was recorded from a specific instance
    /// (used to switch the "active" indicator in the running apps list).
    void tryToSwitchActiveInstance(const QString &instanceId) noexcept
    {
        if (runningRows_.contains(instanceId)) {
            setActiveInstance(instanceId);
        }
    }

signals:
    /// Emitted when the transitioning state changes (any app launching/closing).
    void transitionStateChanged(bool hasTransitioning);
    void contentSizeChanged();

private slots:
    // Upper section
    void rebuildPlatformButtons() noexcept;
    void validateInstanceId() noexcept;
    void onProfileComboChanged() noexcept;
    void onLaunchClicked() noexcept;

    // Lower section: per-row actions
    void onRowPauseOrResumeClicked(const QString &instanceId, bool isResume) noexcept;
    void onRowCloseClicked(const QString &instanceId) noexcept;

    // Lower section: bottom buttons
    void onPauseOrResumeAllClicked(bool isResume) noexcept;
    void onCloseAllClicked() noexcept;

    // AppManager signals
    void onAppLaunchStarted(const QString &instanceId) noexcept;
    void onAppAgentConnected(const QString &instanceId) noexcept;
    void onAppClosed(const QString &instanceId) noexcept;
    void onAppLaunchFailed(const QString &instanceId, const QString &error) noexcept;

protected:
    bool event(QEvent *event) override
    {
        const bool result = QWidget::event(event);

        if (event->type() == QEvent::LayoutRequest) {
            emit contentSizeChanged();
        }

        return result;
    }

private:
    app::AppManager &appManager_;
    core::RecordData &recordData_;
    core::Session &session_;

    core::AppCatalog catalog_;
    std::optional<core::CoreError> androidToolsError_;

    // --- Upper section: launch controls ---
    QComboBox *appCombo_ = nullptr;

    // Platform selection
    QWidget *platformButtonsWidget_ = nullptr;
    QHBoxLayout *platformButtonsLayout_ = nullptr;
    QButtonGroup *platformGroup_ = nullptr;

    // Profile selection
    QStackedWidget *launchStack_ = nullptr;
    QLabel *androidErrorLabel_ = nullptr;
    QComboBox *profileCombo_ = nullptr;
    QLineEdit *instanceIdEdit_ = nullptr;
    QLabel *errorInstanceIdHelpIcon_ = nullptr;
    QPushButton *launchButton_ = nullptr;
    QWidget *warningContainer_ = nullptr;
    QLabel *warningLabel_ = nullptr;
    QLabel *warningHelpIcon_ = nullptr;

    // --- Lower section: running apps ---
    QWidget *runningSection_ = nullptr;
    QScrollArea *runningScrollArea_ = nullptr;
    QVBoxLayout *runningRowsLayout_ = nullptr;
    QMap<QString, RunningAppRow *> runningRows_;
    QToolButton *pauseAllButton_ = nullptr;
    QToolButton *resumeAllButton_ = nullptr;
    QToolButton *closeAllButton_ = nullptr;
    QString activeInstanceId_;

    // Platform button meta-data: vector index == button id == position
    QVector<core::Platform> platformInfos_;
    // Warning tracking
    QMap<QString, QString> profileWarnings_;
    // Pending launch tracking: instanceId -> launch info (for warning lookup)
    struct PendingLaunchInfo {
        QString appId;
        QString profileKey;
    };
    QMap<QString, PendingLaunchInfo> pendingLaunches_;

    // Transition tracking
    QSet<QString> launchingInstances_;
    QSet<QString> closingInstances_;

    // Upper section helpers
    void updateLaunchControls() noexcept;
    void updateWarningDisplay() noexcept;
    void updateProfileWarningColors() noexcept;

    // Lower section helpers
    void updateRunningSection() noexcept;
    void updateBottomButtons() noexcept;
    void updateRowCloseButtons() noexcept;
    void setActiveInstance(const QString &instanceId) noexcept;

    // Shared helpers
    void updateTransitionState() noexcept;

    QString currentAppId() const noexcept;
    QString currentProfileKey() const noexcept;
    QString generateInstanceId(const QString &appId) const noexcept;
};
} // namespace qtiva::record