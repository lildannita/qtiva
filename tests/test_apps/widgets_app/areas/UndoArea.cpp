#include "areas/UndoArea.hpp"

#include "EventLog.hpp"
#include "areas/AreaUtils.hpp"

#include <QHBoxLayout>
#include <QPushButton>
#include <QUndoCommand>
#include <QUndoStack>
#include <QUndoView>
#include <QVBoxLayout>

namespace {
class LoggedCommand : public QUndoCommand {
public:
    LoggedCommand(QUndoStack *stack, EventLog *log, const QString &text)
        : stack_(stack)
        , log_(log)
    {
        setText(text);
    }

    void redo() override
    {
        log_->add(stack_, QStringLiteral("redo ") + text());
    }

    void undo() override
    {
        log_->add(stack_, QStringLiteral("undo ") + text());
    }

private:
    QUndoStack *stack_;
    EventLog *log_;
};
} // namespace

UndoArea::UndoArea(EventLog *log, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("undoArea"));
    auto *layout = new QVBoxLayout(this);

    // Pushing a command runs its redo(), so "Add" logs "redo Command N"
    auto *stack = new QUndoStack(this);
    stack->setObjectName(QStringLiteral("undoStack"));

    auto *group = areas::makeGroup("undoGroup", tr("Undo stack"), this);
    auto *groupLayout = new QVBoxLayout(group);

    auto *buttons = new QHBoxLayout;
    auto *add = areas::makeButton("undoAdd", tr("Add command"), group);
    QObject::connect(add, &QPushButton::clicked, stack, [stack, log, count = 0]() mutable {
        stack->push(new LoggedCommand(stack, log, QStringLiteral("Command %1").arg(++count)));
    });
    buttons->addWidget(add);
    auto *undo = areas::makeButton("undoUndo", tr("Undo"), group);
    QObject::connect(undo, &QPushButton::clicked, stack, &QUndoStack::undo);
    buttons->addWidget(undo);
    auto *redo = areas::makeButton("undoRedo", tr("Redo"), group);
    QObject::connect(redo, &QPushButton::clicked, stack, &QUndoStack::redo);
    buttons->addWidget(redo);
    buttons->addStretch();
    groupLayout->addLayout(buttons);

    auto *view = areas::makeNamed<QUndoView>("undoView", group);
    view->setStack(stack);
    view->setFixedHeight(180);
    groupLayout->addWidget(view);

    layout->addWidget(group);
    layout->addStretch();
}
