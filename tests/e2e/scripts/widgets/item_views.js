// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Item views", 3);

// --- Item widgets ---
delegateClick("obj_viewsListWidget", "Item 25", 24);
expectEvent("viewsListWidget: current Item 25");
delegateDblClick("obj_viewsListWidget", "Item 25", 24);
setText("obj_viewsListWidget", "Item X", 24);
keyEvent("obj_viewsListWidget", "Return", 24);
expectEvent("viewsListWidget: edited [24, 0] = Item X");

delegateClick("obj_viewsTableWidget", "7-2", [7, 2]);
expectEvent("viewsTableWidget: current 7-2");

expandDelegate("obj_viewsTreeWidget", "North", [0]);
expectEvent("viewsTreeWidget: expanded North");
delegateClick("obj_viewsTreeWidget", "North 2", [0, 1]);
expectEvent("viewsTreeWidget: current North 2");
collapseDelegate("obj_viewsTreeWidget", "North", [0]);
expectEvent("viewsTreeWidget: collapsed North");

// --- Model views and cell editors ---
delegateDblClick("obj_viewsTableView", "30", [3, 1]);
setText("obj_viewsTableView", "35", [3, 1]);
keyEvent("obj_viewsTableView", "Return", [3, 1]);
expectEvent("viewsTableView: edited [3, 1] = 35");

delegateDblClick("obj_viewsTableView", "2026-01-01", [0, 2]);
setText("obj_viewsTableView", "2026-03-10", [0, 2]);
keyEvent("obj_viewsTableView", "Return", [0, 2]);
expectEvent("viewsTableView: edited [0, 2] = 2026-03-10");

// The fruit column is edited with a combo box
delegateDblClick("obj_viewsTableView", "Banana", [1, 3]);
selectItem("obj_QComboBox", "Cherry", 2);
keyEvent("obj_viewsTableView", "Return", [1, 3]);
expectEvent("viewsTableView: edited [1, 3] = Cherry");

delegateClick("obj_viewsListView", "Cherry", 2);
expectEvent("viewsListView: current Cherry");

expandDelegate("obj_viewsTreeView", "Vegetables", [1]);
expectEvent("viewsTreeView: expanded Vegetables");
expandDelegate("obj_viewsTreeView", "Potato", [1, 1]);
expectEvent("viewsTreeView: expanded Potato");
delegateClick("obj_viewsTreeView", "Late", [1, 1, 1]);
expectEvent("viewsTreeView: current Late");

// Every column of QColumnView is its own unnamed QListView
delegateClick("obj_QListView", "Vegetables", 1);
expectEvent("viewsColumnView: current Vegetables");
delegateClick("obj_QListView_1", "Potato", 1);
expectEvent("viewsColumnView: current Potato");
delegateClick("obj_QListView_2", "Early", 0);
expectEvent("viewsColumnView: current Early");

// --- Selection ---
delegateClick("obj_viewsSelectionTable", [0, 0]);
expectEvent("viewsSelectionTable: selected [0, 0]");
// Shift+click
setSelection("obj_viewsSelectionTable", [{rows: [0, 1], columns: [0, 2]}], [1, 2]);
expectEvent("viewsSelectionTable: selected [0, 0] [0, 1] [0, 2] [1, 0] [1, 1] [1, 2]");
// Ctrl+click
setSelection("obj_viewsSelectionTable", [{rows: [0, 1], columns: [0, 2]}, {rows: 4, columns: 4}], [4, 4]);
expectEvent("viewsSelectionTable: selected [0, 0] [0, 1] [0, 2] [1, 0] [1, 1] [1, 2] [4, 4]");

closeWindow("obj_mainWindow");
close(widgets_app);
