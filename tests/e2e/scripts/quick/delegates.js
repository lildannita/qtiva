// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

// A failing command throws: the error must contain `text`
function expectError(action, text) {
    try {
        action();
    } catch (e) {
        if (String(e).indexOf(text) < 0) {
            throw new Error("expected an error with '" + text + "', got: " + e);
        }
        return;
    }
    throw new Error("expected an error with '" + text + "', got none");
}

// findDelegates() found the delegates whose `property` has `values`, in this order
function expectDelegates(refs, property, values) {
    assert(refs.length === values.length,
           "expected " + values.length + " delegates, got " + refs.length);
    refs.forEach(function(ref, i) {
        verify(ref, property, values[i]);
    });
}

// Refs to one row of one model carry one key. The key is internal to qtiva, only this
// test reads it: the searches must not pile up keys
function expectSameKey(a, b, same) {
    const key = "__qtivaTargetDelegateKey";
    assert((a[key] === b[key]) === same,
           "expected " + (same ? "the same key" : "other keys") + ", got " + a[key] + " and "
               + b[key]);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Delegates");

// --- ListView over a ListModel, a delegate of its own file ---
// A far row: the view scrolls to it
let file28 = findDelegate("obj_downloadsList", { downloadItemName: "File 28" });
verify(file28, "downloadItemProgress", 96);
mouseClick(file28);
expectEvent("downloadsList: finished File 28");
// The ref keeps the row although the properties it was found by changed
verify(file28, "downloadItemProgress", 100);
verify(file28, "downloadItemState", 2);

// Several rows match: the first one of the model, though the view shows the pinned File 30
let firstPinned = findDelegate("obj_downloadsList", { downloadItemPinned: true });
verify(firstPinned, "downloadItemName", "File 5");
// All of them, in the order of the model: the view is scrolled through
let pinned = findDelegates("obj_downloadsList", { downloadItemPinned: true });
expectDelegates(pinned, "downloadItemName",
                ["File 5", "File 10", "File 15", "File 20", "File 25", "File 30", "File 35", "File 40"]);
mouseClick(pinned[7]);
expectEvent("downloadsList: finished File 40");
mouseClick(pinned[1]);
expectEvent("downloadsList: finished File 10");
// A search over the same rows gives the keys it gave before
expectSameKey(firstPinned, pinned[0], true);
let pinnedAgain = findDelegates("obj_downloadsList", { downloadItemPinned: true });
assert(pinnedAgain.length === pinned.length,
       "expected " + pinned.length + " delegates, got " + pinnedAgain.length);
pinnedAgain.forEach(function(ref, i) {
    expectSameKey(ref, pinned[i], true);
});

// Several conditions: a number and a bool
let file15 = findDelegate("obj_downloadsList", { downloadItemPinned: true, downloadItemProgress: 5 });
verify(file15, "downloadItemName", "File 15");

// An enum of a Qt type by key name
let file5 = findDelegate("obj_downloadsList", { display: "TextUnderIcon", downloadItemProgress: 35 });
verify(file5, "downloadItemName", "File 5");

// The row of file28 is out of sight again: the ref scrolls back to it
findDelegate("obj_downloadsList", { downloadItemName: "File 1" });
verify(file28, "downloadItemProgress", 100);

// Rows inserted and moved before the row of a ref: the ref follows its row, in both views of
// the model
let mirror15 = findDelegate("obj_downloadsMirror", { downloadItemName: "File 15" });
buttonClick("Insert_File_0");
expectEvent("insertDownload: inserted File 0");
verify(file28, "downloadItemName", "File 28");
verify(file15, "downloadItemName", "File 15");
verify(mirror15, "downloadItemName", "File 15");
buttonClick("Move_File_28_to_the_top");
expectEvent("moveDownload: moved File 28");
verify(file28, "downloadItemName", "File 28");
// The moved row keeps its key
expectSameKey(findDelegate("obj_downloadsList", { downloadItemName: "File 28" }), file28, true);
verify(file15, "downloadItemName", "File 15");
mouseClick(mirror15);
expectEvent("downloadsMirror: clicked File 15");

// --- GridView over a JS array: paged through ---
let cell33 = findDelegate("obj_cellsGrid", { cellName: "Cell 33" });
mouseClick(cell33);
expectEvent("cellsGrid: clicked Cell 33");

// A size and an array
let cell7 = findDelegate("obj_cellsGrid", { cellSize: { width: 7, height: 14 } });
verify(cell7, "cellName", "Cell 7");
let cell12 = findDelegate("obj_cellsGrid", { tags: ["Cell 12", "even"] });
verify(cell12, "cellName", "Cell 12");

// An array has no rows to follow: the keys go by the position
let evenNames = [];
for (let i = 2; i <= 40; i += 2) {
    evenNames.push("Cell " + i);
}
let evenCells = findDelegates("obj_cellsGrid", { even: true });
expectDelegates(evenCells, "cellName", evenNames);
expectSameKey(evenCells[5], cell12, true);
findDelegates("obj_cellsGrid", { even: true }).forEach(function(ref, i) {
    expectSameKey(ref, evenCells[i], true);
});
mouseClick(evenCells[19]);
expectEvent("cellsGrid: clicked Cell 40");
mouseClick(evenCells[0]);
expectEvent("cellsGrid: clicked Cell 2");

// --- Repeater ---
let blue = findDelegate("obj_colorsRepeater", { swatch: "blue" });
mouseClick(blue);
expectEvent("colorsRepeater: clicked blue");
// A color by its value, not by its name
let green = findDelegate("obj_colorsRepeater", { swatch: "#008000" });
mouseClick(green);
expectEvent("colorsRepeater: clicked green");

// --- A C++ model and delegate: the enum property of the delegate is an int role ---
// The enum by its key, though the role is an int
let report27 = findDelegate("obj_reportsList", { reportState: "Published" });
verify(report27, "reportName", "Report 27");
mouseClick(report27);
expectEvent("reportsList: clicked Report 27");
// The enum by its number
let report2 = findDelegate("obj_reportsList", { reportName: "Report 2", reportState: 1 });
verify(report2, "reportState", "Review");
// A dynamic property, set from C++
let report12 = findDelegate("obj_reportsList", { reportKey: "REPORT 12" });
verify(report12, "reportName", "Report 12");
verify(report12, "reportKey", "REPORT 12");

// --- DelegateChooser: a property of one name and two types, color and string ---
// "Published" is no color: the swatches do not match, the caption does
let published = findDelegate("obj_mixedList", { label: "Published" });
mouseClick(published);
expectEvent("mixedList: clicked Published");
let red = findDelegate("obj_mixedList", { label: "red" });
mouseClick(red);
expectEvent("mixedList: clicked #ff0000");
// "Archived" is no color, but a caption compares it: the search waits for the caption
buttonClick("Archive_Draft_in_1_s");
let archived = findDelegate("obj_mixedList", { label: "Archived" }, 5);
mouseClick(archived);
expectEvent("mixedList: clicked Archived");
// The swatches have the kind, but no "Archived" color; the captions compare the label, but
// not the kind yet: the search waits, whatever the order of the conditions
expectError(function() {
    findDelegate("obj_mixedList", { kind: "swatch", label: "Archived" }, 1);
}, "Timed out");
// A swatch cannot have either color; the captions compare the label, so the tint they do not
// have is the error
expectError(function() {
    findDelegate("obj_mixedList", { label: "#zz", tint: "#yy" }, 5);
}, "cannot have");
// findDelegates() waits for one match at least
buttonClick("Add_caption_Late_in_1_s");
let late = findDelegates("obj_mixedList", { label: "Late" }, 5);
expectDelegates(late, "label", ["Late"]);
mouseClick(late[0]);
expectEvent("mixedList: clicked Late");
let captions = findDelegates("obj_mixedList", { kind: "caption" });
expectDelegates(captions, "label", ["Archived", "Published", "Late"]);

// --- A far delegate inserts Row 0 at the top while the search scrolls, after Row 5 matched:
// the search starts over, without the rows it found before ---
let marked = findDelegates("obj_growingList", { marked: true });
expectDelegates(marked, "rowName", ["Row 0", "Row 5", "Row 25"]);
// findDelegate() takes the same rows
let firstMarked = findDelegate("obj_growingList", { marked: true });
verify(firstMarked, "rowName", "Row 0");
mouseClick(firstMarked);
expectEvent("growingList: clicked Row 0");
let row25 = findDelegate("obj_growingList", { rowName: "Row 25" });
mouseClick(row25);
expectEvent("growingList: clicked Row 25");

// --- ObjectModel: a ref keeps its position when the items move ---
let hammer = findDelegate("obj_toolsList", { tool: "Hammer" });
mouseClick(hammer);
expectEvent("toolsList: clicked Hammer");
buttonClick("Move_Hammer_to_the_end");
expectEvent("moveHammer: moved Hammer");
verify(hammer, "tool", "Saw");
let movedHammer = findDelegate("obj_toolsList", { tool: "Hammer" });
mouseClick(movedHammer);
expectEvent("toolsList: clicked Hammer");

// --- A model that loads its rows page by page: all pages are searched ---
let records = findDelegates("obj_recordsList", { marked: true }, 10);
expectDelegates(records, "recordName", ["Record 7", "Record 27", "Record 47", "Record 67"]);

// --- A model that gets rows all the time ---
// The rows added since the last frame do not stop a command: the timeouts leave time for a
// few attempts only
checkButton("Grow_feed", true);
let message40 = findDelegate("obj_feedList", { messageName: "Message 40" }, 0.1);
verify(message40, "messageName", "Message 40", 0.1);
mouseClick(message40);
expectEvent("feedList: clicked Message 40");
checkButton("Grow_feed", false);

// --- PathView: three delegates on the path, more in its cache off the path ---
// Every delegate has this width
let fruits = findDelegates("obj_fruitsPath", { width: 60 });
expectDelegates(fruits, "fruit",
                ["Apple", "Banana", "Cherry", "Grape", "Lemon", "Mango", "Orange", "Peach"]);
mouseClick(fruits[0]);
expectEvent("fruitsPath: clicked Apple");
mouseClick(fruits[4]);
expectEvent("fruitsPath: clicked Lemon");
["Apple", "Banana", "Cherry", "Grape", "Lemon", "Mango", "Orange", "Peach"].forEach(
    function(fruit) {
        let item = findDelegate("obj_fruitsPath", { fruit: fruit });
        mouseClick(item);
        expectEvent("fruitsPath: clicked " + fruit);
    });

// --- assert() ---
assert(pinned.length === 8);
assert(true, "a message of a passing check");
expectError(function() {
    assert(captions.length === 2, "two captions");
}, "assert() failed: two captions");
expectError(function() {
    assert(false);
}, "assert() failed");
// Only a bool: a count is no condition, nor is an array, which is true even when empty
expectError(function() {
    assert(pinned.length);
}, "assert() expects a bool, got number");
expectError(function() {
    assert(pinned);
}, "assert() expects a bool, got array");
expectError(function() {
    assert(undefined);
}, "assert() expects a bool, got undefined");
expectError(function() {
    assert(true, 1);
}, "assert() expects a string as its message");

// --- Errors ---
// A value the property of every delegate cannot have fails at once, as in verify()
expectError(function() {
    findDelegate("obj_reportsList", { reportState: "Archived" }, 5);
}, "cannot have");
expectError(function() {
    findDelegate("obj_colorsRepeater", { swatch: "#zz" }, 5);
}, "cannot have");
// Unless another property tells the delegates do not match: then they are waited for
expectError(function() {
    findDelegate("obj_colorsRepeater", { swatch: "#zz", tone: "none" }, 1);
}, "Timed out");
expectError(function() {
    findDelegate("obj_downloadsList", { noSuchProperty: 1 }, 5);
}, "has no property 'noSuchProperty'");
expectError(function() {
    findDelegate("obj_downloadsList", { downloadItemName: "File 99" }, 1);
}, "Timed out");
expectError(function() {
    findDelegates("obj_downloadsList", { downloadItemName: "File 99" }, 1);
}, "Timed out");
expectError(function() {
    findDelegates("obj_downloadsList", { noSuchProperty: 1 }, 5);
}, "has no property 'noSuchProperty'");
// An object property cannot be compared
expectError(function() {
    findDelegate("obj_downloadsList", { contentItem: null }, 1);
}, "cannot be read or compared");
expectError(function() {
    findDelegate("obj_downloadsList", {});
}, "findDelegate() expects a non-empty object");
expectError(function() {
    findDelegates("obj_downloadsList", {});
}, "findDelegates() expects a non-empty object");
// A delegate is no view
expectError(function() {
    findDelegates(pinned[0], { downloadItemPinned: true });
}, "take a view, not a delegate they found");
// Neither is a button
expectError(function() {
    findDelegates("Insert_File_0", { text: "Insert File 0" }, 5);
}, "findDelegates() takes a QML ListView");

// A ref to a removed row fails, after a search in the view dropped its key; the row that
// took its place keeps its own key
let file3 = findDelegate("obj_downloadsList", { downloadItemName: "File 3" });
let file4 = findDelegate("obj_downloadsList", { downloadItemName: "File 4" });
buttonClick("Remove_File_3");
expectEvent("removeDownload: removed File 3");
expectSameKey(findDelegate("obj_downloadsList", { downloadItemName: "File 4" }), file4, true);
setDefaultTimeout(2);
expectError(function() {
    mouseClick(file3);
}, 'delegate {"downloadItemName":"File 3"}');

// A ref to a delegate of a replaced array fails, although the new array has its row
buttonClick("Replace_cells");
expectEvent("replaceCells: second cells");
expectError(function() {
    mouseClick(cell7);
}, "was not found");
let new5 = findDelegate("obj_cellsGrid", { cellName: "New 5" });
mouseClick(new5);
expectEvent("cellsGrid: clicked New 5");
// The first array is back: its old refs stay gone
buttonClick("Replace_cells");
expectEvent("replaceCells: first cells");
expectError(function() {
    mouseClick(cell12);
}, "was not found");
expectError(function() {
    mouseClick(new5);
}, "was not found");
let cell3 = findDelegate("obj_cellsGrid", { cellName: "Cell 3" });
mouseClick(cell3);
expectEvent("cellsGrid: clicked Cell 3");
// A row of the array that came back gets a new key, not the key of the old ref
expectSameKey(findDelegate("obj_cellsGrid", { cellName: "Cell 33" }), cell33, false);

// --- appPlatform() ---
const platform = {
    linux: Platform.Linux,
    macos: Platform.MacOS,
    windows: Platform.Windows,
    android: Platform.Android
}[getEnv("E2E_PLATFORM")];
assert(platform !== undefined, "unknown E2E_PLATFORM");
assert(appPlatform(quick_app) === platform);
expectError(function() {
    appPlatform({});
}, "Invalid application handle");

// --- appState() and waitForClose() ---
assert(appState(quick_app) === AppState.Running);
expectError(function() {
    waitForClose(quick_app, 0.5);
}, "Application is still running after 500 ms");
expectError(function() {
    appState({});
}, "Invalid application handle");
expectError(function() {
    waitForClose(quick_app, "1");
}, "Incorrect API usage");
// The app closes on its own when its last window closes
closeWindow("obj_mainWindow");
waitForClose(quick_app);
assert(appState(quick_app) === AppState.Closed);
// close() of an app that has closed on its own passes
close(quick_app);
assert(appState(quick_app) === AppState.Closed);
assert(appPlatform(quick_app) === platform);
