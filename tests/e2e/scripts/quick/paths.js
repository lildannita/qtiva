// The event log shows the last event of the app as "<text>: <event>": nothing on this page
// has an objectName.
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Paths");

// --- Siblings of one type ---
buttonClick("Same_1");
expectEvent("Same 1: clicked");
buttonClick("Same_2");
expectEvent("Same 2: clicked");
buttonClick("Same_3");
expectEvent("Same 3: clicked");
setText("obj_TextField", "a");
keyEvent("obj_TextField", "Return");
expectEvent("First field: finished a");
setText("obj_TextField_1", "b");
keyEvent("obj_TextField_1", "Return");
expectEvent("Second field: finished b");
checkButton("Unnamed_check", true);
expectEvent("Unnamed check: on");
checkButton("Unnamed_check", false);
expectEvent("Unnamed check: off");
mouseAreaClick("obj_QQuickMouseArea");
expectEvent("Unnamed area: clicked");

// --- Nesting ---
buttonClick("Nested");
expectEvent("Nested: clicked");

// --- Siblings added and removed ---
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
close(quick_app);
