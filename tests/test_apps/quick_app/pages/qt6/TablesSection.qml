import QtQuick
import QtQuick.Controls

// Qt 6: TableView with an edit delegate and TreeView, both on models from main.cpp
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

        // A tap makes the cell current; a key opens the editor of the current cell
        selectionModel: ItemSelectionModel {
            onCurrentChanged: function(current) {
                section.area.report(table, "current " + tableModel.data(current));
            }
        }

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

    TreeView {
        id: tree

        function nameAt(row) {
            return treeModel.data(index(row, 0));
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

        selectionModel: ItemSelectionModel {
            onCurrentChanged: function(current) {
                section.area.report(tree, "current " + treeModel.data(current));
            }
        }

        delegate: TreeViewDelegate {
        }

    }

}
