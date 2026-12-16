#pragma once

#include <QWidget>

class EventLog;
class QMenuBar;

// Menus: the main window menu bar (filled here), tool bar, context menu, tool button menu,
// actions with shortcuts and standalone shortcuts.
// Commands: triggerAction, keyEvent.
class MenusArea : public QWidget {
public:
    MenusArea(EventLog *log, QMenuBar *menuBar, QWidget *parent = nullptr);
};
