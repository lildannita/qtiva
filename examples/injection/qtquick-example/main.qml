import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: appWindow

    width: 300
    height: 150
    visible: true
    title: "QtQuick Example"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 10

        Item {
            // spacer
            Layout.fillHeight: true
            implicitHeight: 0
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: "Button is " + (button.checked ? "checked" : "not checked")
        }

        Button {
            id: button

            Layout.fillWidth: true
            text: "Push Button"
            checkable: true
        }

        Item {
            // spacer
            Layout.fillHeight: true
            implicitHeight: 0
        }

    }

}
