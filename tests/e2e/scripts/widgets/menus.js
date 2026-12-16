// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Menus", 4);

// --- Menu bar ---
// Written by hand: the native menu bar of macOS is not recorded (roadmap, question 15)
triggerAction("Save");
expectEvent("menusSave: triggered");
triggerAction("first_txt");
expectEvent("menusRecentFirst: triggered");
triggerAction("Word_wrap");
expectEvent("menusWordWrap: on");
triggerAction("Word_wrap");
expectEvent("menusWordWrap: off");

// --- Tool bar and tool button menu ---
buttonClick("Cut");
expectEvent("menusCut: triggered");
buttonClick("Paste");
expectEvent("menusPaste: triggered");

triggerAction("Second");
expectEvent("menusPopupSecond: triggered");

// --- Context menu ---
// The right click and Esc are left out: on playback a right click opens no context
// menu (TODO in mouse_gesture.cpp), triggerAction() works without it
triggerAction("Rename");
expectEvent("menusContextRename: triggered");

// --- Shortcuts ---
keyEvent("obj_menusAreaScroll", "F5");
expectEvent("menusRefresh: activated");
keyEvent("obj_menusAreaScroll", "Ctrl+K");
keyEvent("obj_menusAreaScroll", "Ctrl+C");
expectEvent("menusChord: activated");
keyEvent("obj_menusAreaScroll", "Ctrl+S");
expectEvent("menusSave: triggered");

closeWindow("obj_mainWindow");
close(widgets_app);
