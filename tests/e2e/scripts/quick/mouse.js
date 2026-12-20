// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Mouse");

// --- Canvas ---
mouseAreaClick("obj_mouseCanvas");
expectEvent("mouseCanvas: pressed left at (150, 100)");
mouseClick("obj_mouseCanvas", MouseButton.RightButton, 199, 117);
expectEvent("mouseCanvas: pressed right at (199, 117)");
mouseClick("obj_mouseCanvas", MouseButton.MiddleButton, 144, 65);
expectEvent("mouseCanvas: pressed middle at (144, 65)");
mouseAreaDblClick("obj_mouseCanvas");
expectEvent("mouseCanvas: double clicked left at (150, 100)");
mouseAreaHold("obj_mouseCanvas", 1000);
expectEvent("mouseCanvas: pressed left at (150, 100)");
// The wheel is not recorded, the step is written by hand
wheelEvent("obj_mouseCanvas", 0, 0, 0, -120);
expectEvent("mouseCanvas: wheel -120");

// --- Flickable ---
setValue("obj_mouseFlickableScrollBar", 0.5);
verify("obj_mouseFlickableScrollBar", "position", "0.5");
expectEvent("mouseFlickable: scrolled to "
            + Math.round(Number(getProperty("obj_mouseFlickable", "contentY"))));
setValue("obj_mouseFlickableScrollBar", 0);
expectEvent("mouseFlickable: scrolled to 0");

closeWindow("obj_mainWindow");
close(quick_app);
