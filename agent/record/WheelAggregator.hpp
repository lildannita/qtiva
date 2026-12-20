#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QTimer>

QT_BEGIN_NAMESPACE
class QObject;
class QWheelEvent;
QT_END_NAMESPACE

namespace qtiva::agent::record {
class WheelAggregator : public QObject {
    Q_OBJECT

public:
    explicit WheelAggregator(QObject *parent = nullptr) noexcept;
    void accumulate(QObject *target, const QWheelEvent *event) noexcept;

signals:
    void actionReady(const QJsonObject &action);

public slots:
    void flush() noexcept;

private:
    QTimer timer_;
    QPointer<QObject> target_;
    QPoint pixelDelta_;
    QPoint angleDelta_;
    Qt::KeyboardModifiers modifiers_ = Qt::NoModifier;

    void reset() noexcept
    {
        target_ = nullptr;
        pixelDelta_ = {};
        angleDelta_ = {};
        modifiers_ = Qt::NoModifier;
    }
};
} // namespace qtiva::agent::record
