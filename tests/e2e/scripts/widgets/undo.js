// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Undo", 5);

// --- Buttons ---
buttonDblClick("Add_command");
expectEvent("undoStack: redo Command 2");
buttonClick("Add_command");
expectEvent("undoStack: redo Command 3");
buttonClick("Undo");
expectEvent("undoStack: undo Command 3");
buttonClick("Redo");
expectEvent("undoStack: redo Command 3");

// --- Undo view ---
// "<empty>" is the state before all commands: the commands are undone down to the first one
undoCommand("obj_undoView", "<empty>", 0);
expectEvent("undoStack: undo Command 1");
undoCommand("obj_undoView", "Command 2", 2);
expectEvent("undoStack: redo Command 2");

// A new command drops the undone Command 3
buttonClick("Add_command");
expectEvent("undoStack: redo Command 4");

closeWindow("obj_mainWindow");
close(widgets_app);
