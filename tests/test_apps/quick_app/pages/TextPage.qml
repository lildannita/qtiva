import QtQuick 2.15
import QtQuick.Controls 2.15

// Text: text fields, multi-line editors, plain TextInput and TextEdit, editable spin box and
// combo box, and Enter, Tab and Esc in a field.
// Commands: setText, typeText, keyEvent.
AreaPage {
    id: page

    // Same names as QKeySequence::PortableText gives in widgets_app
    readonly property var keyNames: ({
        [Qt.Key_Return]: "Return",
        [Qt.Key_Enter]: "Enter",
        [Qt.Key_Escape]: "Esc",
        [Qt.Key_Tab]: "Tab",
        [Qt.Key_Backtab]: "Backtab"
    })

    objectName: "textArea"

    // The log shows what a field holds when the user is done with it, not every keystroke
    Section {
        objectName: "textLineGroup"
        title: qsTr("Text fields")

        TextField {
            id: line

            objectName: "textLine"
            placeholderText: qsTr("Plain")
            onEditingFinished: page.report(line, "finished " + text)
        }

        TextField {
            id: password

            objectName: "textPassword"
            placeholderText: qsTr("Password")
            echoMode: TextInput.Password
            onEditingFinished: page.report(password, "finished " + text)
        }

        TextField {
            id: mask

            objectName: "textMask"
            inputMask: "000-000;_"
            onEditingFinished: page.report(mask, "finished " + text)
        }

        // editingFinished is not emitted while the text is not acceptable
        TextField {
            id: validated

            objectName: "textValidated"
            placeholderText: qsTr("Integer 0-999")
            onEditingFinished: page.report(validated, "finished " + text)

            validator: IntValidator {
                bottom: 0
                top: 999
            }

        }

        TextField {
            id: keys

            objectName: "textKeys"
            placeholderText: qsTr("Enter, Tab, Esc")
            Keys.onPressed: function(event) {
                if (page.keyNames[event.key] !== undefined)
                    page.report(keys, "key " + page.keyNames[event.key]);
            }
        }

    }

    // They have no editingFinished worth logging: scripts verify their text directly
    Section {
        objectName: "textMultiGroup"
        title: qsTr("Multi-line editors")

        TextArea {
            objectName: "textTextArea"
            width: 250
            height: 80
            placeholderText: "TextArea"
        }

        Rectangle {
            width: 250
            height: 80
            border.width: 1

            TextEdit {
                objectName: "textEdit"
                anchors.fill: parent
                anchors.margins: 4
            }

        }

    }

    Section {
        objectName: "textPlainGroup"
        title: qsTr("Plain TextInput")

        Rectangle {
            width: 200
            height: 30
            border.width: 1

            TextInput {
                id: input

                objectName: "textInput"
                anchors.fill: parent
                anchors.margins: 4
                verticalAlignment: TextInput.AlignVCenter
                onEditingFinished: page.report(input, "finished " + text)
            }

        }

    }

    Section {
        objectName: "textOtherGroup"
        title: qsTr("Editable spin box and combo box")

        SpinBox {
            id: spin

            objectName: "textSpin"
            from: 0
            to: 1000
            editable: true
            onValueChanged: page.report(spin, "value " + value)
        }

        ComboBox {
            id: combo

            objectName: "textCombo"
            editable: true
            model: ["Apple", "Banana", "Cherry"]
            onAccepted: page.report(combo, "finished " + editText)
        }

    }

}
