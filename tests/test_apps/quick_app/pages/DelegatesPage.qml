import Qt.labs.qmlmodels 1.0
import QtQml.Models 2.15
import QtQuick 2.15
import QtQuick.Controls 2.15
import QuickApp 1.0

// Delegates found by their property values: findDelegate, findDelegates.
// downloadsList: a ListModel, an item model; its delegate is a component of its own file; rows
// are inserted, moved and removed; downloadsMirror shows the same model. reportsList: a C++
// model and a C++ delegate whose enum property is an int role, with a dynamic property.
// cellsGrid: a JS array, the view is paged through; the array is replaced. colorsRepeater: a
// Repeater, all delegates exist. mixedList: a DelegateChooser. growingList: a delegate inserts
// a row. toolsList: an ObjectModel. fruitsPath: a PathView with cached delegates.
// recordsList: a C++ model that loads its rows page by page. feedList: a C++ model that keeps
// getting rows while its box is checked.
// Clicks change a row or log which delegate was hit.
AreaPage {
    id: page

    // The arrays of cellsGrid
    readonly property var firstCells: {
        const cells = [];
        for (let i = 1; i <= 40; ++i) cells.push({
            "name": "Cell " + i,
            "number": i
        })
        return cells;
    }
    readonly property var secondCells: {
        const cells = [];
        for (let i = 1; i <= 10; ++i) cells.push({
            "name": "New " + i,
            "number": i
        })
        return cells;
    }
    // growingList inserts a row once, when it creates a far delegate
    property bool grown: false

    objectName: "delegatesArea"

    // 40 rows, more than the view shows: a far row needs a scroll
    ListModel {
        id: downloads

        Component.onCompleted: {
            for (let i = 1; i <= 40; ++i) append({
                "downloadItemName": "File " + i,
                "downloadItemState": i % 3,
                "downloadItemProgress": (i * 7) % 100,
                "downloadItemPinned": i % 5 === 0
            })
        }
    }

    Section {
        objectName: "downloadsGroup"
        title: qsTr("ListView with custom delegates")

        ListView {
            id: downloadsList

            objectName: "downloadsList"
            width: 300
            height: 180
            clip: true
            model: downloads

            // A click finishes the download: the properties a script found the row by change
            delegate: DownloadItem {
                onClicked: {
                    downloads.setProperty(index, "downloadItemProgress", 100);
                    downloads.setProperty(index, "downloadItemState", DownloadItem.Finished);
                    page.report(downloadsList, "finished " + downloadItemName);
                }
            }

        }

        Button {
            id: removeDownload

            objectName: "removeDownload"
            text: qsTr("Remove File 3")
            onClicked: {
                for (let i = 0; i < downloads.count; ++i) {
                    if (downloads.get(i).downloadItemName === "File 3") {
                        downloads.remove(i);
                        page.report(removeDownload, "removed File 3");
                        return ;
                    }
                }
            }
        }

        // A row inserted and a row moved before a row a script holds a ref to
        Button {
            id: insertDownload

            objectName: "insertDownload"
            text: qsTr("Insert File 0")
            onClicked: {
                downloads.insert(0, {
                    "downloadItemName": "File 0",
                    "downloadItemState": 0,
                    "downloadItemProgress": 0,
                    "downloadItemPinned": false
                });
                page.report(insertDownload, "inserted File 0");
            }
        }

        Button {
            id: moveDownload

            objectName: "moveDownload"
            text: qsTr("Move File 28 to the top")
            onClicked: {
                for (let i = 0; i < downloads.count; ++i) {
                    if (downloads.get(i).downloadItemName === "File 28") {
                        downloads.move(i, 0, 1);
                        page.report(moveDownload, "moved File 28");
                        return ;
                    }
                }
            }
        }

        // A second view of the same model: its refs follow the rows too
        ListView {
            id: downloadsMirror

            objectName: "downloadsMirror"
            width: 300
            height: 90
            clip: true
            model: downloads

            delegate: Text {
                property string downloadItemName: model.downloadItemName

                width: ListView.view.width
                height: 30
                text: downloadItemName

                TapHandler {
                    onTapped: page.report(downloadsMirror, "clicked " + downloadItemName)
                }

            }

        }

        // A C++ model and a C++ delegate
        ListView {
            id: reportsList

            objectName: "reportsList"
            width: 300
            height: 180
            clip: true
            model: reportsModel

            delegate: ReportRow {
                id: reportRow

                width: ListView.view.width
                height: 30
                reportName: model.reportName
                reportState: model.reportState

                Text {
                    anchors.centerIn: parent
                    text: reportRow.reportName
                }

                TapHandler {
                    onTapped: page.report(reportsList, "clicked " + reportRow.reportName)
                }

            }

        }

    }

    Section {
        objectName: "cellsGroup"
        title: qsTr("GridView and Repeater")

        GridView {
            id: cellsGrid

            objectName: "cellsGrid"
            width: 300
            height: 180
            clip: true
            cellWidth: 100
            cellHeight: 60
            model: page.firstCells

            delegate: Rectangle {
                property string cellName: modelData.name
                property bool even: modelData.number % 2 === 0
                property size cellSize: Qt.size(modelData.number, modelData.number * 2)
                property var tags: [modelData.name, even ? "even" : "odd"]

                width: 96
                height: 56
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: cellName
                }

                TapHandler {
                    onTapped: page.report(cellsGrid, "clicked " + cellName)
                }

            }

        }

        Row {
            objectName: "colorsRow"
            spacing: 4

            Repeater {
                id: colorsRepeater

                objectName: "colorsRepeater"
                model: ["red", "green", "blue", "orange"]

                delegate: Rectangle {
                    property color swatch: modelData
                    property string tone: modelData

                    width: 40
                    height: 40
                    color: swatch

                    TapHandler {
                        onTapped: page.report(colorsRepeater, "clicked " + modelData)
                    }

                }

            }

        }

        // Switches between two arrays: refs to the delegates of an array are gone
        // once it is replaced, even after it comes back
        Button {
            id: replaceCells

            property bool second: false

            objectName: "replaceCells"
            text: qsTr("Replace cells")
            onClicked: {
                second = !second;
                cellsGrid.model = second ? page.secondCells : page.firstCells;
                page.report(replaceCells, second ? "second cells" : "first cells");
            }
        }

    }

    Section {
        objectName: "mixedGroup"
        title: qsTr("DelegateChooser and PathView")

        // Delegates of two components with a property of one name and two types: a value
        // that is no color is no error while a caption may still have it
        ListView {
            id: mixedList

            objectName: "mixedList"
            width: 300
            height: 180
            clip: true

            model: ListModel {
                id: mixedModel

                ListElement {
                    kind: "swatch"
                    text: "red"
                }

                ListElement {
                    kind: "swatch"
                    text: "green"
                }

                ListElement {
                    kind: "caption"
                    text: "Draft"
                }

                ListElement {
                    kind: "caption"
                    text: "Published"
                }

            }

            delegate: DelegateChooser {
                role: "kind"

                DelegateChoice {
                    roleValue: "swatch"

                    delegate: Rectangle {
                        id: swatchRow

                        property string kind: model.kind
                        property color label: model.text
                        // A second color the captions do not have
                        property color tint: model.text

                        width: ListView.view.width
                        height: 30
                        color: label

                        TapHandler {
                            onTapped: page.report(mixedList, "clicked " + swatchRow.label)
                        }

                    }

                }

                DelegateChoice {
                    roleValue: "caption"

                    delegate: Text {
                        id: captionRow

                        property string kind: model.kind
                        property string label: model.text

                        width: ListView.view.width
                        height: 30
                        text: label

                        TapHandler {
                            onTapped: page.report(mixedList, "clicked " + captionRow.label)
                        }

                    }

                }

            }

        }

        // The caption gets a value a script waits for, which the swatches cannot have
        Button {
            id: archiveDraft

            objectName: "archiveDraft"
            text: qsTr("Archive Draft in 1 s")
            onClicked: archiveTimer.start()

            Timer {
                id: archiveTimer

                interval: 1000
                onTriggered: {
                    for (let i = 0; i < mixedModel.count; ++i) {
                        if (mixedModel.get(i).text === "Draft") {
                            mixedModel.setProperty(i, "text", "Archived");
                            return ;
                        }
                    }
                }
            }

        }

        // A row a script waits for with findDelegates()
        Button {
            id: addCaption

            objectName: "addCaption"
            text: qsTr("Add caption Late in 1 s")
            onClicked: addCaptionTimer.start()

            Timer {
                id: addCaptionTimer

                interval: 1000
                onTriggered: mixedModel.append({
                    "kind": "caption",
                    "text": "Late"
                })
            }

        }

        // A far delegate inserts a row at the top when it is created: the rows
        // change while a search scrolls the view
        ListView {
            id: growingList

            objectName: "growingList"
            width: 300
            height: 180
            clip: true

            model: ListModel {
                id: growingModel

                Component.onCompleted: {
                    for (let i = 1; i <= 30; ++i) append({
                        "rowName": "Row " + i
                    })
                }
            }

            delegate: Rectangle {
                id: growingRow

                property string rowName: model.rowName
                // Row 5 matches before the insert, the inserted row before Row 25
                property bool marked: rowName === "Row 0" || rowName === "Row 5" || rowName === "Row 25"

                width: ListView.view.width
                height: 30
                border.width: 1
                Component.onCompleted: {
                    if (rowName === "Row 20" && !page.grown) {
                        page.grown = true;
                        growingModel.insert(0, {
                            "rowName": "Row 0"
                        });
                    }
                }

                Text {
                    anchors.centerIn: parent
                    text: growingRow.rowName
                }

                TapHandler {
                    onTapped: page.report(growingList, "clicked " + growingRow.rowName)
                }

            }

        }

        // An ObjectModel: its items move without a change of the count
        ListView {
            id: toolsList

            objectName: "toolsList"
            width: 300
            height: 90
            clip: true

            model: ObjectModel {
                id: toolsModel

                Text {
                    property string tool: "Hammer"

                    width: 300
                    height: 30
                    text: tool

                    TapHandler {
                        onTapped: page.report(toolsList, "clicked " + parent.tool)
                    }

                }

                Text {
                    property string tool: "Saw"

                    width: 300
                    height: 30
                    text: tool

                    TapHandler {
                        onTapped: page.report(toolsList, "clicked " + parent.tool)
                    }

                }

                Text {
                    property string tool: "Drill"

                    width: 300
                    height: 30
                    text: tool

                    TapHandler {
                        onTapped: page.report(toolsList, "clicked " + parent.tool)
                    }

                }

            }

        }

        Button {
            id: moveHammer

            objectName: "moveHammer"
            text: qsTr("Move Hammer to the end")
            onClicked: {
                toolsModel.move(0, toolsModel.count - 1);
                page.report(moveHammer, "moved Hammer");
            }
        }

        // Three delegates on the path and more in the cache, off the path
        PathView {
            id: fruitsPath

            objectName: "fruitsPath"
            width: 300
            height: 60
            pathItemCount: 3
            cacheItemCount: 4
            model: ["Apple", "Banana", "Cherry", "Grape", "Lemon", "Mango", "Orange", "Peach"]

            path: Path {
                startX: 50
                startY: 30

                PathLine {
                    x: 250
                    y: 30
                }

            }

            delegate: Rectangle {
                id: fruitItem

                property string fruit: modelData

                width: 60
                height: 40
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: fruitItem.fruit
                }

                TapHandler {
                    onTapped: page.report(fruitsPath, "clicked " + fruitItem.fruit)
                }

            }

        }

        // The model loads the next rows when the view gets to the last one
        ListView {
            id: recordsList

            objectName: "recordsList"
            width: 300
            height: 90
            clip: true
            model: pagedModel

            delegate: Text {
                property string recordName: model.recordName
                // One row of every page
                property bool marked: index % 20 === 6

                width: ListView.view.width
                height: 30
                text: recordName
            }

        }

        CheckBox {
            objectName: "growFeed"
            text: qsTr("Grow feed")
            onCheckedChanged: feedModel.growing = checked
        }

        ListView {
            id: feedList

            objectName: "feedList"
            width: 300
            height: 90
            clip: true
            model: feedModel

            delegate: Text {
                id: feedRow

                property string messageName: model.messageName

                width: ListView.view.width
                height: 30
                text: messageName

                TapHandler {
                    onTapped: page.report(feedList, "clicked " + feedRow.messageName)
                }

            }

        }

    }

}
