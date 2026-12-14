import QtQuick
// The native macOS style of Qt 6.5 warns about its own TreeViewDelegate
import QtQuick.Controls.Basic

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
