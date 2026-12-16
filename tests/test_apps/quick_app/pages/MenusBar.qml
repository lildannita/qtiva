import QtQuick 2.15
import QtQuick.Controls 2.15

// The window menu bar, part of the Menus area: main.qml sets it as ApplicationWindow.menuBar
MenuBar {
    id: bar

    property var log

    objectName: "menuBar"

    Menu {
        objectName: "menusFileMenu"
        title: qsTr("&File")

        Action {
            id: save

            objectName: "menusSave"
            text: qsTr("&Save")
            shortcut: StandardKey.Save
            onTriggered: bar.log.add(save, "triggered")
        }

        Menu {
            objectName: "menusRecentMenu"
            title: qsTr("Open &recent")

            Action {
                id: recentFirst

                objectName: "menusRecentFirst"
                text: "first.txt"
                onTriggered: bar.log.add(recentFirst, "triggered")
            }

            Action {
                id: recentSecond

                objectName: "menusRecentSecond"
                text: "second.txt"
                onTriggered: bar.log.add(recentSecond, "triggered")
            }

        }

        MenuSeparator {
        }

        Action {
            id: wrap

            objectName: "menusWordWrap"
            text: qsTr("&Word wrap")
            checkable: true
            onTriggered: bar.log.add(wrap, wrap.checked ? "on" : "off")
        }

        // Must never reach the log: playback has to refuse a disabled action
        Action {
            id: disabledAction

            objectName: "menusDisabled"
            text: qsTr("Disabled")
            enabled: false
            onTriggered: bar.log.add(disabledAction, "triggered")
        }

    }

}
