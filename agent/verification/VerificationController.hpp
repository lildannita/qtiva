#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QEvent>

namespace qtiva::agent::verification {
class HighlightOverlay;

// Top-level orchestrator for verification mode.
//   AUT press/touch -> Qt's QPA layer
//                   -> QApplication::notify
//                      -> app-level event filter (this controller)
//                         receiver = QWindow-like
//                         -> return false (pass through)
//                      -> QQuickWindow / QWidgetWindow internal dispatch
//                         -> scene-graph hit-test: finds real target item
//                         -> QCoreApplication::sendEvent(target, event)
//                            -> app-level event filter (us again)
//                               receiver = real target
//                               -> processReceiver(receiver)
//                               -> return true (swallow)

class VerificationController final : public QObject {
    Q_OBJECT
public:
    explicit VerificationController(QObject *parent = nullptr) noexcept;

    bool handleEvent(QObject *receiver, QEvent *event) noexcept;

signals:
    void verificationDataReady(const QJsonObject &payload);
    void verificationPropertiesReady(const QJsonObject &payload);

public slots:
    void selectElement(const QJsonObject &msg) noexcept;
    void clearVerification() noexcept;
    void changeMode(bool active) noexcept;

private:
    enum class SelectionIntent {
        PrimarySelect,
        ResetToBase,
    };

    struct LastPress {
        QEvent::Type type = QEvent::None;
        Qt::MouseButton mouseButton = Qt::NoButton;
        QDateTime timestamp;
        QPoint globalPos;
        QString targetPath;

        bool isDuplicateAndUpdate(QEvent::Type t, Qt::MouseButton button, const QPoint &pos,
                                  const QString &path) noexcept;
        void reset() noexcept;
    };
    LastPress lastPress_;
    bool active_ = false;

    HighlightOverlay *overlay_ = nullptr;
    QPointer<QObject> currentSelected_;
    QPointer<QObject> lastRawHit_;
    // Address-string -> live pointer, rebuilt on every new element tree.
    // Used to resolve kSelectElement messages from the daemon in O(1).
    QHash<QString, QPointer<QObject>> lastTreeIndex_;

    bool isOverlayObject(const QObject *obj) const noexcept;

    // Process a press that landed on a real target (not a window)
    void processReceiver(QObject *receiver, SelectionIntent intent) noexcept;
    // Queue a pointer-grab release on `receiver` to happen AFTER the
    // current event is fully dispatched by Qt. Synchronous ungrab from
    // inside the event filter is overwritten by Qt's own post-delivery
    // auto-grab logic; only a queued release actually sticks.
    void scheduleGrabRelease(QObject *receiver) noexcept;

    void emitDataForTarget(QObject *target) noexcept;
    void emitPropertiesForTarget(QObject *target) noexcept;
    void indexElementTree(QObject *root) noexcept;
    QObject *resolveByAddress(const QString &address) const noexcept;
};
} // namespace qtiva::agent::verification
