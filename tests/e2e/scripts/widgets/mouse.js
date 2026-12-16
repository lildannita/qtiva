// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Mouse", 7);

// --- Canvas ---
mouseClick("obj_mouseCanvas", MouseButton.LeftButton, 65, 79);
expectEvent("mouseCanvas: pressed left at (65, 79)");
mouseClick("obj_mouseCanvas", MouseButton.RightButton, 162, 63);
expectEvent("mouseCanvas: pressed right at (162, 63)");
mouseDblClick("obj_mouseCanvas", MouseButton.LeftButton, 104, 149);
expectEvent("mouseCanvas: double clicked left at (104, 149)");
wheelEvent("obj_mouseCanvas", -4, -25, -8, -50);
expectEvent("mouseCanvas: wheel -50");

// --- Scroll area ---
setValue("obj_QScrollBar", 534);
expectEvent("mouseScroll: scrolled to 534");
setValue("obj_QScrollBar", 368);
expectEvent("mouseScroll: scrolled to 368");
const pageStep = Number(getProperty("obj_QScrollBar", "pageStep"));
changeValue("obj_QScrollBar", ChangeType.PageStepAdd);
expectEvent("mouseScroll: scrolled to " + (368 + pageStep));
changeValue("obj_QScrollBar", ChangeType.PageStepAdd);
expectEvent("mouseScroll: scrolled to " + (368 + 2 * pageStep));

closeWindow("obj_mainWindow");
close(widgets_app);
