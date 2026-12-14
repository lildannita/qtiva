import QtQuick
import QtQuick.Controls

Item {
    TreeView {
        objectName: "treeView"
        anchors.fill: parent
        clip: true
        model: treeModel

        delegate: TreeViewDelegate {
        }

    }

}
