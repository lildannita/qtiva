import QtQuick 2.15
import QtQuick.Controls 2.15

// Buttons: buttons, round, tool and delay buttons, check boxes, radio buttons, switch,
// MouseArea and TapHandler.
// Commands: buttonClick, buttonDblClick, buttonPress, checkButton, mouseAreaClick,
// mouseAreaDblClick, mouseAreaPress, touchClick, touchDblClick.
AreaPage {
    id: page

    objectName: "buttonsArea"

    Section {
        objectName: "buttonsPushGroup"
        title: qsTr("Buttons")

        // The count tells a double click (two clicks) from a single one
        Button {
            id: push

            property int count: 0

            objectName: "buttonsPush"
            text: qsTr("Push")
            onClicked: page.report(push, "clicked (" + (++count) + ")")
        }

        Button {
            id: pressRelease

            objectName: "buttonsPressRelease"
            text: qsTr("Press and release")
            onPressed: page.report(pressRelease, "pressed")
            onReleased: page.report(pressRelease, "released")
        }

        Button {
            id: toggle

            objectName: "buttonsToggle"
            text: qsTr("Toggle")
            checkable: true
            onCheckedChanged: page.report(toggle, checked ? "on" : "off")
        }

        Button {
            id: mnemonic

            property int count: 0

            objectName: "buttonsMnemonic"
            // Mnemonics are off on macOS, Alt+M clicks it elsewhere
            text: qsTr("&Mnemonic")
            onClicked: page.report(mnemonic, "clicked (" + (++count) + ")")
        }

        RoundButton {
            id: round

            property int count: 0

            objectName: "buttonsRound"
            text: "+"
            onClicked: page.report(round, "clicked (" + (++count) + ")")
        }

        ToolButton {
            id: tool

            property int count: 0

            objectName: "buttonsTool"
            text: qsTr("Tool")
            onClicked: page.report(tool, "clicked (" + (++count) + ")")
        }

        DelayButton {
            id: delay

            objectName: "buttonsDelay"
            text: qsTr("Hold 1 s")
            delay: 1000
            onActivated: page.report(delay, "activated")
        }

        // Must never reach the log: playback has to refuse a disabled button
        Button {
            id: disabled

            objectName: "buttonsDisabled"
            text: qsTr("Disabled")
            enabled: false
            onClicked: page.report(disabled, "clicked")
        }

    }

    Section {
        objectName: "buttonsCheckGroup"
        title: qsTr("Check boxes and switch")

        CheckBox {
            id: check

            objectName: "buttonsCheck"
            text: qsTr("Check box")
            onCheckedChanged: page.report(check, checked ? "checked" : "unchecked")
        }

        CheckBox {
            id: tristate

            objectName: "buttonsTristate"
            text: qsTr("Tristate check box")
            tristate: true
            onCheckStateChanged: page.report(tristate, ["unchecked", "partially checked", "checked"][checkState])
        }

        Switch {
            id: switchControl

            objectName: "buttonsSwitch"
            text: qsTr("Switch")
            onCheckedChanged: page.report(switchControl, checked ? "on" : "off")
        }

    }

    Section {
        objectName: "buttonsRadioGroup"
        title: qsTr("Radio buttons")

        RadioButton {
            id: radioA

            objectName: "buttonsRadioA"
            text: qsTr("Option A")
            onCheckedChanged: {
                if (checked)
                    page.report(radioA, "selected");

            }
        }

        RadioButton {
            id: radioB

            objectName: "buttonsRadioB"
            text: qsTr("Option B")
            onCheckedChanged: {
                if (checked)
                    page.report(radioB, "selected");

            }
        }

        RadioButton {
            id: radioC

            objectName: "buttonsRadioC"
            text: qsTr("Option C")
            onCheckedChanged: {
                if (checked)
                    page.report(radioC, "selected");

            }
        }

    }

    Section {
        objectName: "buttonsHandlersGroup"
        title: qsTr("MouseArea and TapHandler")

        Rectangle {
            objectName: "buttonsMouseAreaFrame"
            width: 160
            height: 60
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: qsTr("MouseArea")
            }

            MouseArea {
                id: mouseArea

                property int count: 0

                objectName: "buttonsMouseArea"
                anchors.fill: parent
                onClicked: page.report(mouseArea, "clicked (" + (++count) + ")")
                onDoubleClicked: page.report(mouseArea, "double clicked")
                onPressAndHold: page.report(mouseArea, "pressed and held")
            }

        }

        Rectangle {
            objectName: "buttonsTapFrame"
            width: 160
            height: 60
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: qsTr("TapHandler")
            }

            TapHandler {
                id: tapHandler

                property int count: 0

                objectName: "buttonsTapHandler"
                onTapped: page.report(tapHandler, "tapped (" + (++count) + ")")
                onDoubleTapped: page.report(tapHandler, "double tapped")
                onLongPressed: page.report(tapHandler, "long pressed")
            }

        }

    }

}
