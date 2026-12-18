// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Item_views");

// --- ListView ---
delegateClick("obj_viewsList", 1);
expectEvent("viewsList: clicked Item 2");
delegateDblClick("obj_viewsList", 3);
expectEvent("viewsList: double clicked Item 4");
delegateClick("obj_viewsList", 27);
expectEvent("viewsList: clicked Item 28");

// --- GridView ---
delegateClick("obj_viewsGrid", 4);
expectEvent("viewsGrid: clicked Item 5");
delegateDblClick("obj_viewsGrid", 7);
expectEvent("viewsGrid: double clicked Item 8");
delegateClick("obj_viewsGrid", 25);
expectEvent("viewsGrid: clicked Item 26");

// --- PathView ---
delegateClick("obj_viewsPath", 2);
expectEvent("viewsPath: clicked Cherry");
selectViewItem("obj_viewsPath", 3);
verify("obj_viewsPath", "currentIndex", "3");
delegateClick("obj_viewsPath", 7);
expectEvent("viewsPath: clicked Peach");
delegateDblClick("obj_viewsPath", 5);
expectEvent("viewsPath: double clicked Mango");

// --- TreeView ---
expandDelegate("obj_viewsTree", [0]);
expectEvent("viewsTree: expanded Node 0");
expandDelegate("obj_viewsTree", [0, 0]);
expectEvent("viewsTree: expanded Node 0.0");
delegateClick("obj_viewsTree", [0, 0, 1]);
expectEvent("viewsTree: current Node 0.0.1");
collapseDelegate("obj_viewsTree", [0, 0]);
expectEvent("viewsTree: collapsed Node 0.0");
collapseDelegate("obj_viewsTree", [0]);
expectEvent("viewsTree: collapsed Node 0");
expandDelegate("obj_viewsTree", [27]);
expectEvent("viewsTree: expanded Node 27");
delegateClick("obj_viewsTree", [27, 3]);
expectEvent("viewsTree: current Node 27.3");

closeWindow("obj_mainWindow");
close(quick_app);
