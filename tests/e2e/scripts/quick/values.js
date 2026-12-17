// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Values");

// --- Sliders, dial and scroll bar ---
setValue("obj_valuesSlider", 30);
expectEvent("valuesSlider: value 30");
setValue("obj_valuesVerticalSlider", 70);
expectEvent("valuesVerticalSlider: value 70");
setValue("obj_valuesRangeSlider", 20, 80);
expectEvent("valuesRangeSlider: range 20-80");
setValue("obj_valuesDial", 40);
expectEvent("valuesDial: value 40");
setValue("obj_valuesScrollBar", 0.5);
expectEvent("valuesScrollBar: position 0.50");

// --- Tumbler, spin box and combo box ---
selectItem("obj_valuesTumbler", 7);
expectEvent("valuesTumbler: index 7");

changeValue("obj_valuesSpin", ChangeType.Up);
expectEvent("valuesSpin: value 51");
changeValue("obj_valuesSpin", ChangeType.DblUp);
expectEvent("valuesSpin: value 53");
changeValue("obj_valuesSpin", ChangeType.Down);
expectEvent("valuesSpin: value 52");
changeValue("obj_valuesSpin", ChangeType.DblDown);
expectEvent("valuesSpin: value 50");

selectItem("obj_valuesCombo", "Blue", 2);
expectEvent("valuesCombo: selected Blue");

// --- Tab bar and swipe view ---
buttonClick("Two");
expectEvent("valuesTabBar: tab Two");
buttonClick("Three");
expectEvent("valuesTabBar: tab Three");
buttonClick("One");
expectEvent("valuesTabBar: tab One");

selectViewItem("obj_valuesSwipe", 1);
expectEvent("valuesSwipe: page 2");
selectViewItem("obj_valuesSwipe", 2);
expectEvent("valuesSwipe: page 3");

closeWindow("obj_mainWindow");
close(quick_app);
