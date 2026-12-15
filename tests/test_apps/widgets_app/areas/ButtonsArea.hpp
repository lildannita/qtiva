#pragma once

#include <QWidget>

class EventLog;

// Buttons: push, tool, command link, check and radio buttons.
// Commands: buttonClick, buttonDblClick, buttonPress, checkButton, triggerAction.
class ButtonsArea : public QWidget {
public:
    explicit ButtonsArea(EventLog *log, QWidget *parent = nullptr);
};
