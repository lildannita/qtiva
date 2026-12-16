#pragma once

#include <QWidget>

class QLabel;
class QPlainTextEdit;

// Every handler reports here as "<source>: <event>"; scripts verify the "lastEvent" label.
// The source is the objectName; unnamed objects (the Paths area) pass their text instead.
class EventLog : public QWidget {
public:
    explicit EventLog(QWidget *parent = nullptr);

    void add(const QObject *source, const QString &event);
    void add(const QString &source, const QString &event);
    QString lastEvent() const;

private:
    QLabel *lastEvent_;
    QPlainTextEdit *history_;
};
