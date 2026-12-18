// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Item_views");

// No edit delegate on Qt 5: the first column edits in a field of the delegate itself
setText("obj_viewsTable", "edited", [2, 0]);
keyEvent("obj_viewsTable", "Return", [2, 0]);
expectEvent("viewsTable: edited [2, 0] = edited");

closeWindow("obj_mainWindow");
close(quick_app);
