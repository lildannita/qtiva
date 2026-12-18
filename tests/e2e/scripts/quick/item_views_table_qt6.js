// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Item_views");

// A click makes the cell current, a double click opens its edit delegate
delegateClick("obj_viewsTable", [1, 1]);
expectEvent("viewsTable: current r1c1");
delegateClick("obj_viewsTable", [3, 2]);
expectEvent("viewsTable: current r3c2");
delegateClick("obj_viewsTable", [20, 6]);
expectEvent("viewsTable: current r20c6");
delegateClick("obj_viewsTable", [2, 1]);
expectEvent("viewsTable: current r2c1");

delegateDblClick("obj_viewsTable", [2, 1]);
setText("obj_viewsTable", "edited", [2, 1]);
keyEvent("obj_viewsTable", "Return", [2, 1]);
expectEvent("viewsTable: edited [2, 1] = edited");

closeWindow("obj_mainWindow");
close(quick_app);
