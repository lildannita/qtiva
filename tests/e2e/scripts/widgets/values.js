// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

// Sliders, dial and scroll bar: range 0-100, single step 1, page step 10.
// Every change type they take, with the value it gives when the steps go in
// this order from 50
var sliderSteps = [
    { type: ChangeType.Up, value: 51 },
    { type: ChangeType.Down, value: 50 },
    { type: ChangeType.SingleStepAdd, value: 51 },
    { type: ChangeType.SingleStepSub, value: 50 },
    { type: ChangeType.PageStepAdd, value: 60 },
    { type: ChangeType.PageStepSub, value: 50 },
    { type: ChangeType.ToMaximum, value: 100 },
    { type: ChangeType.ToMinimum, value: 0 },
];

function checkSliderSteps(id, objectName) {
    setValue(id, 50);
    expectEvent(objectName + ": value 50");
    for (var i = 0; i < sliderSteps.length; ++i) {
        changeValue(id, sliderSteps[i].type);
        expectEvent(objectName + ": value " + sliderSteps[i].value);
    }
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Values", 2);

// --- Sliders ---
// A click on the groove moves the handle by a page step with Fusion, but to the
// clicked point on macOS: scripts give the page step directly
checkSliderSteps("obj_valuesSlider", "valuesSlider");
checkSliderSteps("obj_valuesVerticalSlider", "valuesVerticalSlider");
checkSliderSteps("obj_valuesDial", "valuesDial");
checkSliderSteps("obj_valuesScrollBar", "valuesScrollBar");

// --- Spin box arrows ---
// A double click on an arrow steps twice
changeValue("obj_valuesSpin", ChangeType.Up);
expectEvent("valuesSpin: value 51");
changeValue("obj_valuesSpin", ChangeType.Down);
expectEvent("valuesSpin: value 50");
changeValue("obj_valuesSpin", ChangeType.DblUp);
expectEvent("valuesSpin: value 52");
changeValue("obj_valuesSpin", ChangeType.DblDown);
expectEvent("valuesSpin: value 50");

changeValue("obj_valuesDoubleSpin", ChangeType.Up);
expectEvent("valuesDoubleSpin: value 5.5");
changeValue("obj_valuesDoubleSpin", ChangeType.Down);
expectEvent("valuesDoubleSpin: value 5");
changeValue("obj_valuesDoubleSpin", ChangeType.DblUp);
expectEvent("valuesDoubleSpin: value 6");
changeValue("obj_valuesDoubleSpin", ChangeType.DblDown);
expectEvent("valuesDoubleSpin: value 5");

// --- Combo box ---
// The font combo box is left out: font names differ between platforms
selectItem("obj_valuesCombo", "Blue", 2);
expectEvent("valuesCombo: selected Blue");

// --- Tabs and tool box ---
selectTabItem("obj_qt_tabwidget_tabbar_2", "Two", 1);
expectEvent("valuesTabs: tab Two");
buttonClick("Three");
expectEvent("valuesToolBox: page Three");

closeWindow("obj_mainWindow");
close(widgets_app);
