#pragma once

#include <QWidget>

class EventLog;

// Undo: an undo stack shown in QUndoView.
// Commands: undoCommand.
class UndoArea : public QWidget {
public:
    explicit UndoArea(EventLog *log, QWidget *parent = nullptr);
};
