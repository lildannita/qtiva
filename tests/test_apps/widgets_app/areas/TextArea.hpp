#pragma once

#include <QWidget>

class EventLog;

// Text: line edits, multi-line editors, spin boxes, date and time edits, key sequence edit,
// editable combo box, and Enter, Tab and Esc in a field.
// Commands: setText, typeText, keyEvent.
class TextArea : public QWidget {
public:
    explicit TextArea(EventLog *log, QWidget *parent = nullptr);
};
