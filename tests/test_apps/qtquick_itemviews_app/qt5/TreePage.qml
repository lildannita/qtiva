import QtQuick 2.15
import QtQuick.TreeView 2.15

Item {
    TreeView {
        objectName: "treeView"
        anchors.fill: parent
        clip: true
        model: treeModel
    }

}
