import QtQuick 2.15
import QtQuick.Controls 2.15

// Mouse: a canvas that logs positions and a Flickable.
// Commands: mouseClick, mouseDblClick, wheelEvent.
AreaPage {
    id: page

    function pointName(mouse) {
        return "(" + Math.round(mouse.x) + ", " + Math.round(mouse.y) + ")";
    }

    function buttonName(button) {
        switch (button) {
        case Qt.LeftButton:
            return "left";
        case Qt.RightButton:
            return "right";
        case Qt.MiddleButton:
            return "middle";
        default:
            return "other";
        }
    }

    objectName: "mouseArea"

    // Fixed size: recorded positions stay valid on every platform
    Section {
        objectName: "mouseCanvasGroup"
        title: qsTr("Canvas")

        Rectangle {
            objectName: "mouseCanvasFrame"
            width: 300
            height: 200
            border.width: 1

            MouseArea {
                id: canvas

                objectName: "mouseCanvas"
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                onPressed: function(mouse) {
                    page.report(canvas, "pressed " + page.buttonName(mouse.button) + " at "
                                + page.pointName(mouse));
                }
                onDoubleClicked: function(mouse) {
                    page.report(canvas, "double clicked " + page.buttonName(mouse.button) + " at "
                                + page.pointName(mouse));
                }
                onWheel: function(wheel) {
                    page.report(canvas, "wheel " + wheel.angleDelta.y);
                }
            }

        }

    }

    // The scroll is logged once it settles, not on every frame
    Section {
        objectName: "mouseFlickGroup"
        title: qsTr("Flickable")

        Flickable {
            id: flickable

            objectName: "mouseFlickable"
            width: 250
            height: 150
            clip: true
            contentHeight: lines.height
            onContentYChanged: settle.restart()

            Column {
                id: lines

                Repeater {
                    model: 50

                    Label {
                        text: "Line " + (index + 1)
                    }

                }

            }

            ScrollBar.vertical: ScrollBar {
                objectName: "mouseFlickableScrollBar"
            }

        }

        Timer {
            id: settle

            interval: 300
            onTriggered: page.report(flickable, "scrolled to " + Math.round(flickable.contentY))
        }

    }

}
