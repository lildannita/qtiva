#pragma once

#include <QWidget>

class EventLog;

// Windows: modal dialog, message box, second top-level window and a button created later.
// Commands: closeDialog, closeWindow, waitFor, waitForCreation.
class WindowsArea : public QWidget {
public:
    explicit WindowsArea(EventLog *log, QWidget *parent = nullptr);
};
