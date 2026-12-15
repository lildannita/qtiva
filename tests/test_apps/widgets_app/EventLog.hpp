#pragma once

#include <QWidget>

class QLabel;
class QPlainTextEdit;

// Every handler reports here as "<objectName>: <event>"; scripts verify the "lastEvent" label.
class EventLog : public QWidget {
public:
    explicit EventLog(QWidget *parent = nullptr);

    void add(const QObject *source, const QString &event);
    QString lastEvent() const;

private:
    QLabel *lastEvent_;
    QPlainTextEdit *history_;
};
