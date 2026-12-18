import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.TreeView 2.15

// Qt 5: TableView without an edit delegate (the first column edits in a field of the delegate
// itself) and the qt-extensions TreeView, both on models from main.cpp
Section {
    id: section

    property var area

    objectName: "viewsTablesGroup"
    title: qsTr("TableView and TreeView")

    Connections {
        function onDataChanged(topLeft) {
            section.area.report(table, "edited [" + topLeft.row + ", " + topLeft.column + "] = " + tableModel.data(topLeft));
        }

        target: tableModel
    }

    TableView {
        id: table

        objectName: "viewsTable"
        width: Math.min(400, parent.width)
        height: 200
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

    TreeView {
        id: tree

        function nameAt(row) {
            return treeModel.data(mapToModel(viewIndex(0, row)));
        }

        objectName: "viewsTree"
        width: Math.min(400, parent.width)
        height: 200
        clip: true
        model: treeModel
        onExpanded: function(row) {
            section.area.report(tree, "expanded " + nameAt(row));
        }
        onCollapsed: function(row) {
            section.area.report(tree, "collapsed " + nameAt(row));
        }
        onCurrentModelIndexChanged: {
            section.area.report(tree, "current " + treeModel.data(currentModelIndex));
        }
    }

}
