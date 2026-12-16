import QtQuick 2.15
import QtQuick.Controls 2.15

// Menus: the window menu bar (MenusBar.qml), tool bar, button menu, context menu and
// standalone shortcuts.
// Commands: triggerAction, keyEvent.
AreaPage {
    id: page

    objectName: "menusArea"

    Section {
        objectName: "menusToolGroup"
        title: qsTr("Tool bar and button menu")

        ToolBar {
            objectName: "menusToolBar"

            Row {
                ToolButton {
                    id: cut

                    objectName: "menusCut"
                    text: qsTr("Cut")
                    onClicked: page.report(cut, "clicked")
                }

                ToolButton {
                    id: copy

                    objectName: "menusCopy"
                    text: qsTr("Copy")
                    onClicked: page.report(copy, "clicked")
                }

                ToolButton {
                    id: paste

                    objectName: "menusPaste"
                    text: qsTr("Paste")
                    onClicked: page.report(paste, "clicked")
                }

            }

        }

        Button {
            objectName: "menusPopupButton"
            text: qsTr("Popup")
            onClicked: popupMenu.popup()

            Menu {
                id: popupMenu

                objectName: "menusPopupMenu"

                Action {
                    id: popupFirst

                    objectName: "menusPopupFirst"
                    text: qsTr("First")
                    onTriggered: page.report(popupFirst, "triggered")
                }

                Action {
                    id: popupSecond

                    objectName: "menusPopupSecond"
                    text: qsTr("Second")
                    onTriggered: page.report(popupSecond, "triggered")
                }

            }

        }

    }

    Section {
        objectName: "menusContextGroup"
        title: qsTr("Context menu")

        Rectangle {
            objectName: "menusContextTarget"
            width: 250
            height: 60
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: qsTr("Right-click here")
            }

            MouseArea {
                objectName: "menusContextArea"
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onClicked: contextMenu.popup()
            }

            Menu {
                id: contextMenu

                objectName: "menusContextMenu"

                Action {
                    id: rename

                    objectName: "menusContextRename"
                    text: qsTr("Rename")
                    onTriggered: page.report(rename, "triggered")
                }

                Action {
                    id: remove

                    objectName: "menusContextDelete"
                    text: qsTr("Delete")
                    onTriggered: page.report(remove, "triggered")
                }

            }

        }

    }

    // Enabled only while this page is shown, like a QShortcut of a widget in widgets_app
    Section {
        objectName: "menusShortcutsGroup"
        title: qsTr("Shortcuts")

        Label {
            text: qsTr("F5, Ctrl+K Ctrl+C, and Ctrl+S from the File menu")
        }

        Shortcut {
            id: refresh

            objectName: "menusRefresh"
            sequence: "F5"
            enabled: page.visible
            onActivated: page.report(refresh, "activated")
        }

        Shortcut {
            id: chord

            objectName: "menusChord"
            sequence: "Ctrl+K, Ctrl+C"
            enabled: page.visible
            onActivated: page.report(chord, "activated")
        }

    }

}
