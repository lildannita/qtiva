// The event log shows the last event of the app as "<text>: <event>": nothing on this tab
// has an objectName.
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Paths", 8);

// --- Siblings of one class ---
// Unnamed siblings of one class differ by their index: QPushButton, QPushButton_1, ...
buttonClick("Same_1");
expectEvent("Same 1: clicked");
buttonClick("Same_2");
expectEvent("Same 2: clicked");
buttonClick("Same_3");
expectEvent("Same 3: clicked");
setText("obj_QLineEdit", "a");
keyEvent("obj_QLineEdit", "Return");
expectEvent("First field: finished a");
setText("obj_QLineEdit_1", "b");
keyEvent("obj_QLineEdit_1", "Return");
expectEvent("Second field: finished b");
checkButton("Unnamed_check", true);
expectEvent("Unnamed check: on");
checkButton("Unnamed_check", false);
expectEvent("Unnamed check: off");

// --- Nesting ---
buttonClick("Nested");
expectEvent("Nested: clicked");

// --- Siblings added and removed ---
// A path holds the index at the moment of the action: the first item has the same path,
// whichever item it is
buttonClick("Remove_first_item");
expectEvent("Remove first item: removed Item 1");
buttonClick("Item_2");
expectEvent("Item 2: clicked");
buttonClick("Add_item");
expectEvent("Add item: added Item 4");
buttonClick("Remove_first_item");
expectEvent("Remove first item: removed Item 2");
buttonClick("Remove_first_item");
expectEvent("Remove first item: removed Item 3");
// Item 4 is the first item now: the id of Item 2 holds the same path
buttonClick("Item_2");
expectEvent("Item 4: clicked");

closeWindow("obj_mainWindow");
close(widgets_app);
