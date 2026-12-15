#pragma once

#include <QMainWindow>

class EventLog;
class QTabWidget;

class MainWindow : public QMainWindow {
public:
    MainWindow();

    EventLog *eventLog() const
    {
        return eventLog_;
    }

private:
    QTabWidget *areas_;
    EventLog *eventLog_;

    void addArea(QWidget *area, const QString &title);
};
