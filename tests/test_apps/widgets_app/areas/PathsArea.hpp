#pragma once

#include <QWidget>

class EventLog;

// Paths: nothing inside this area has an objectName, so qtiva builds paths from classes and
// indexes. Siblings of one class, nesting, and siblings added and removed while a script runs.
// The log names objects by their text.
class PathsArea : public QWidget {
public:
    explicit PathsArea(EventLog *log, QWidget *parent = nullptr);
};
