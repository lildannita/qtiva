#pragma once

#include <QWidget>

class EventLog;

// Values: sliders, dial, scroll bar, spin box arrows, combo boxes, inner tabs, tool box and
// calendar.
// Commands: setValue, changeValue, selectItem, selectTabItem, wheelEvent.
class ValuesArea : public QWidget {
public:
    explicit ValuesArea(EventLog *log, QWidget *parent = nullptr);
};
