import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "pages"

ApplicationWindow {
    id: window

    objectName: "mainWindow"
    width: 900
    height: 700
    visible: true
    title: "quick_app"

    menuBar: MenusBar {
        log: eventLog
    }

    // Tabs keep their own width and the bar scrolls: the window can be as narrow as a phone
    header: TabBar {
        id: areas

        objectName: "areas"

        TabButton {
            objectName: "areasButtons"
            text: qsTr("Buttons")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasText"
            text: qsTr("Text")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasValues"
            text: qsTr("Values")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasItemViews"
            text: qsTr("Item views")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasMenus"
            text: qsTr("Menus")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasPopups"
            text: qsTr("Popups")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasMouse"
            text: qsTr("Mouse")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasPaths"
            text: qsTr("Paths")
            width: implicitWidth
        }

        TabButton {
            objectName: "areasDelegates"
            text: qsTr("Delegates")
            width: implicitWidth
        }

    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: areas.currentIndex

            ButtonsPage {
                log: eventLog
            }

            TextPage {
                log: eventLog
            }

            ValuesPage {
                log: eventLog
            }

            ItemViewsPage {
                log: eventLog
            }

            MenusPage {
                log: eventLog
            }

            PopupsPage {
                log: eventLog
            }

            MousePage {
                log: eventLog
            }

            PathsPage {
                log: eventLog
            }

            DelegatesPage {
                log: eventLog
            }

        }

        EventLog {
            id: eventLog

            Layout.fillWidth: true
        }

    }

}
