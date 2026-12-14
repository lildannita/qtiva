import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15

ApplicationWindow {
    id: main

    width: Screen.width / 2.5
    height: Screen.height / 1.5
    visible: true
    title: qsTr("Item views")

    StackLayout {
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        TreePage {
        }

        TablePage {
        }

    }

    header: TabBar {
        id: tabBar

        objectName: "tabBar"

        TabButton {
            objectName: "tabTreeView"
            text: qsTr("TreeView")
        }

        TabButton {
            objectName: "tabTableView"
            text: qsTr("TableView")
        }

    }

}
