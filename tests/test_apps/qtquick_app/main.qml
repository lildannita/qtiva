import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15

Window {
    id: root

    property int counter: 0

    objectName: "rootWindow"
    visible: true
    width: 400
    height: 300
    title: "QtQuick Test App"

    ColumnLayout {
        objectName: "mainColumn"
        anchors.centerIn: parent
        spacing: 20

        Text {
            id: counterText

            objectName: "counterText"
            text: "Counter: " + root.counter
            font.pixelSize: 24
            horizontalAlignment: Text.AlignHCenter
            Layout.alignment: Qt.AlignHCenter
        }

        Button {
            objectName: "clickButton"
            text: "Click me"
            Layout.alignment: Qt.AlignHCenter
            onClicked: {
                root.counter++;
            }
        }

    }

}
