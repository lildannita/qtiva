import QtQuick 2.15
import QtQuick.Controls 2.15

// Item views: ListView, GridView, PathView, TableView and TreeView (TablesSection, one file
// per Qt major), cell editing on Qt 6.
// Commands: selectViewItem, delegateClick, delegateDblClick, expandDelegate, collapseDelegate,
// typeText and keyEvent with a cell position.
AreaPage {
    id: page

    // Delegates have no handlers of their own (a handler inside a delegate is open question
    // 10): a TapHandler on the view logs which delegate was hit
    function nameAt(view, eventPoint) {
        const flickX = view.contentX === undefined ? 0 : view.contentX;
        const flickY = view.contentY === undefined ? 0 : view.contentY;
        const index = view.indexAt(eventPoint.position.x + flickX, eventPoint.position.y + flickY);
        return index < 0 ? "nothing" : view.model.get(index).name;
    }

    objectName: "itemViewsArea"

    ListModel {
        id: fruits

        ListElement {
            name: "Apple"
        }

        ListElement {
            name: "Banana"
        }

        ListElement {
            name: "Cherry"
        }

        ListElement {
            name: "Grape"
        }

        ListElement {
            name: "Lemon"
        }

        ListElement {
            name: "Mango"
        }

        ListElement {
            name: "Orange"
        }

        ListElement {
            name: "Peach"
        }

    }

    // 30 items, more than the view shows: selecting a far item needs a scroll
    ListModel {
        id: longList

        Component.onCompleted: {
            for (let i = 1; i <= 30; ++i)
                append({
                "name": "Item " + i
            });
        }
    }

    Section {
        objectName: "viewsListGroup"
        title: qsTr("ListView, GridView and PathView")

        ListView {
            id: list

            objectName: "viewsList"
            width: 200
            height: 180
            clip: true
            model: longList

            TapHandler {
                onTapped: function(eventPoint) {
                    page.report(list, "clicked " + page.nameAt(list, eventPoint));
                }
                onDoubleTapped: function(eventPoint) {
                    page.report(list, "double clicked " + page.nameAt(list, eventPoint));
                }
            }

            delegate: Rectangle {
                width: ListView.view.width
                height: 30
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: name
                }

            }

        }

        GridView {
            id: grid

            objectName: "viewsGrid"
            width: 300
            height: 180
            clip: true
            cellWidth: 100
            cellHeight: 60
            model: longList

            TapHandler {
                onTapped: function(eventPoint) {
                    page.report(grid, "clicked " + page.nameAt(grid, eventPoint));
                }
                onDoubleTapped: function(eventPoint) {
                    page.report(grid, "double clicked " + page.nameAt(grid, eventPoint));
                }
            }

            delegate: Rectangle {
                width: 96
                height: 56
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: name
                }

            }

        }

        PathView {
            id: pathView

            objectName: "viewsPath"
            width: 300
            height: 180
            model: fruits

            TapHandler {
                onTapped: function(eventPoint) {
                    page.report(pathView, "clicked " + page.nameAt(pathView, eventPoint));
                }
                onDoubleTapped: function(eventPoint) {
                    page.report(pathView, "double clicked " + page.nameAt(pathView, eventPoint));
                }
            }

            delegate: Rectangle {
                width: 70
                height: 30
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: name
                }

            }

            path: Path {
                startX: 150
                startY: 20

                PathQuad {
                    x: 150
                    y: 160
                    controlX: 330
                    controlY: 90
                }

                PathQuad {
                    x: 150
                    y: 20
                    controlX: -30
                    controlY: 90
                }

            }

        }

    }

    TablesSection {
        area: page
    }

}
