#pragma once

#include <QWidget>

class EventLog;

// Item views: list, table, tree and column views, item widgets, cell editors (text, number,
// date, combo box) and selection.
// Commands: selectViewItem, delegateClick, delegateDblClick, expandDelegate, collapseDelegate,
// setSelection, clearSelection, typeText and keyEvent with a cell position.
class ItemViewsArea : public QWidget {
public:
    explicit ItemViewsArea(EventLog *log, QWidget *parent = nullptr);
};
