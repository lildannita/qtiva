#pragma once

#include <QJsonObject>
#include <QObject>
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
    int pixelDx_ = 0;
    int pixelDy_ = 0;
    int angleDx_ = 0;
    int angleDy_ = 0;
    Qt::KeyboardModifiers modifiers_ = Qt::NoModifier;

    void reset() noexcept
    {
        target_ = nullptr;
        pixelDx_ = 0;
        pixelDy_ = 0;
        angleDx_ = 0;
        angleDy_ = 0;
        modifiers_ = Qt::NoModifier;
    }
};
} // namespace qtiva::agent::record
