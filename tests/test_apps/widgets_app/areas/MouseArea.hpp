#pragma once

#include <QWidget>

class EventLog;

// Mouse: a widget with no button or value semantics and a scroll area.
// Commands: mouseClick, mouseDblClick, wheelEvent.
class MouseArea : public QWidget {
public:
    explicit MouseArea(EventLog *log, QWidget *parent = nullptr);
};
