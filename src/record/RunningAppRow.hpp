#pragma once

#include <QPixmap>
#include <QString>
#include <QTimer>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QStackedWidget;
class QToolButton;
QT_END_NAMESPACE

namespace qtiva::record {
class RunningAppRow : public QWidget {
    Q_OBJECT
public:
    enum class State {
        Launching, ///< Agent not yet connected.
        Running, ///< Fully operational.
        Paused, ///< Recording paused for this app.
        Closing, ///< Graceful shutdown in progress.
    };

    RunningAppRow(const QString &instanceId, const QString &appId, const QString &profileKey,
                  const QString &platformIconPath, QWidget *parent = nullptr) noexcept;

    void setState(State state) noexcept;
    State state() const noexcept
    {
        return state_;
    }
    void setActive(bool active) noexcept;
    bool isActive() const noexcept
    {
        return active_;
    }
    const QString &instanceId() const noexcept
    {
        return instanceId_;
    }

    /// Enable or disable management buttons (used during transition blocking).
    void setButtonsEnabled(bool enabled) noexcept;

signals:
    void pauseOrResumeClicked(const QString &instanceId, bool isResume);
    void closeClicked(const QString &instanceId);

private slots:
    void onSpinnerTick() noexcept;

private:
    QString instanceId_;
    State state_ = State::Launching;
    bool active_ = false;

    // Display labels
    QLabel *activeIcon_ = nullptr;
    QLabel *instanceIdLabel_ = nullptr;
    QLabel *appIdLabel_ = nullptr;
    QLabel *profileLabel_ = nullptr;
    QLabel *platformIconLabel_ = nullptr;

    // Active area
    QPixmap activeIconPixmap_;

    // Play/Pause area: [0] = spinner, [1] = toggle button (pause/play icon)
    QStackedWidget *playPauseStack_ = nullptr;
    QLabel *playPauseSpinner_ = nullptr;
    QToolButton *playPauseButton_ = nullptr;

    // Close area: [0] = spinner, [1] = close button
    QStackedWidget *closeStack_ = nullptr;
    QLabel *closeSpinner_ = nullptr;
    QToolButton *closeButton_ = nullptr;

    // Spinner animation
    QTimer spinnerTimer_;
    QPixmap spinnerBasePixmap_;
    int spinnerAngle_ = 0;

    void startSpinner() noexcept;
    void stopSpinner() noexcept;
};
} // namespace qtiva::record
