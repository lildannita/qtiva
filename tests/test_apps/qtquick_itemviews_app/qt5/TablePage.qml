import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    TableView {
        objectName: "tableView"
        anchors.fill: parent
        clip: true
        columnSpacing: 1
        rowSpacing: 1
        model: tableModel

        delegate: Rectangle {
            implicitWidth: 100
            implicitHeight: 40
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: display
                visible: column !== 0
            }

            // Qt 5 has no edit delegate: the first column edits in a field
            // of the delegate itself
            TextField {
                anchors.fill: parent
                anchors.margins: 2
                visible: column === 0
                text: display
                horizontalAlignment: TextInput.AlignHCenter
                onEditingFinished: model.display = text
            }

        }

    }

}
