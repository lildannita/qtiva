import QtQuick
import QtQuick.Controls.Basic

Item {
    TableView {
        objectName: "tableView"
        anchors.fill: parent
        clip: true
        columnSpacing: 1
        rowSpacing: 1
        model: tableModel
        // Editing on a key needs it: the key opens the editor of the current cell
        selectionModel: ItemSelectionModel {}

        delegate: Rectangle {
            implicitWidth: 100
            implicitHeight: 40
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: display
            }

            TableView.editDelegate: TextField {
                anchors.fill: parent
                text: display
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                TableView.onCommit: display = text
            }

        }

    }

}
