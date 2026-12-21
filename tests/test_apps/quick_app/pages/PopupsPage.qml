import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15

// Popups: popup, modal popup without dimming, modal dialog, drawer, second window, a button
// created later and an exit of the app after a delay.
// Commands: closeDialog, closeWindow, waitFor, waitForCreation.
AreaPage {
    id: page

    objectName: "popupsArea"

    Section {
        objectName: "popupsOpenGroup"
        title: qsTr("Popups and windows")

        Button {
            objectName: "popupsOpenPopup"
            text: qsTr("Popup")
            onClicked: popup.open()
        }

        Button {
            objectName: "popupsOpenUndimmed"
            text: qsTr("Modal popup without dimming")
            onClicked: undimmedPopup.open()
        }

        Button {
            objectName: "popupsOpenDialog"
            text: qsTr("Dialog")
            onClicked: dialog.open()
        }

        Button {
            objectName: "popupsOpenDrawer"
            text: qsTr("Drawer")
            onClicked: drawer.open()
        }

        Button {
            objectName: "popupsOpenWindow"
            text: qsTr("Second window")
            onClicked: {
                secondWindow.show();
                secondWindow.raise();
            }
        }

    }

    // The button appears 2 s after the click: playback has to wait for it
    Section {
        id: delayGroup

        property bool created: false

        objectName: "popupsDelayGroup"
        title: qsTr("Created later")

        Button {
            objectName: "popupsStartDelay"
            text: qsTr("Create a button in 2 s")
            onClicked: delayTimer.start()
        }

        Timer {
            id: delayTimer

            interval: 2000
            onTriggered: {
                if (!delayGroup.created) {
                    const button = delayedButton.createObject(delayGroup.items);
                    delayGroup.created = true;
                    page.report(button, "created");
                }
            }
        }

        // The app exits while a script waits for something
        Button {
            objectName: "popupsStartExit"
            text: qsTr("Exit in 1 s")
            onClicked: exitTimer.start()
        }

        Timer {
            id: exitTimer

            interval: 1000
            onTriggered: Qt.quit()
        }

        Component {
            id: delayedButton

            Button {
                id: delayed

                objectName: "popupsDelayedButton"
                text: qsTr("Delayed")
                onClicked: page.report(delayed, "clicked")
            }

        }

    }

    Popup {
        id: popup

        objectName: "popupsPopup"
        anchors.centerIn: Overlay.overlay
        onClosed: page.report(popup, "closed")

        Button {
            id: popupButton

            objectName: "popupsPopupButton"
            text: qsTr("Click and close")
            onClicked: {
                page.report(popupButton, "clicked");
                popup.close();
            }
        }

    }

    // Modal without dimming: QQuickOverlay itself takes a press past it, there is no dimmer
    Popup {
        id: undimmedPopup

        objectName: "popupsUndimmedPopup"
        modal: true
        dim: false
        anchors.centerIn: Overlay.overlay
        onClosed: page.report(undimmedPopup, "closed")

        Label {
            text: qsTr("Click past me")
        }

    }

    Dialog {
        id: dialog

        objectName: "popupsDialog"
        title: qsTr("Dialog")
        modal: true
        anchors.centerIn: Overlay.overlay
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: page.report(dialog, "accepted name = " + dialogName.text)
        onRejected: page.report(dialog, "rejected")

        TextField {
            id: dialogName

            objectName: "popupsDialogName"
            placeholderText: qsTr("Name")
        }

    }

    Drawer {
        id: drawer

        objectName: "popupsDrawer"
        width: 200
        edge: Qt.LeftEdge

        Button {
            id: drawerButton

            objectName: "popupsDrawerButton"
            text: qsTr("In the drawer")
            onClicked: page.report(drawerButton, "clicked")
        }

    }

    Window {
        id: secondWindow

        objectName: "popupsSecondWindow"
        title: qsTr("Second window")
        width: 300
        height: 120
        onClosing: page.report(secondWindow, "closed")

        Button {
            id: secondWindowButton

            objectName: "secondWindowButton"
            anchors.centerIn: parent
            text: qsTr("Click me")
            onClicked: page.report(secondWindowButton, "clicked")
        }

    }

}
