import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// Every handler reports here as "<source>: <event>"; scripts verify the "lastEvent" label.
// The source is the objectName; unnamed items (the Paths page) pass their text instead.
ColumnLayout {
    function add(source, event) {
        const name = typeof source === "string" ? source : source.objectName;
        const line = name + ": " + event;
        lastEvent.text = line;
        history.append(line);
    }

    objectName: "eventLogPanel"

    RowLayout {
        Layout.fillWidth: true

        Label {
            text: qsTr("Last event:")
        }

        Label {
            id: lastEvent

            objectName: "lastEvent"
            Layout.fillWidth: true
            elide: Text.ElideRight
        }

    }

    // A text area in a scroll view has no frame of its own
    Frame {
        Layout.fillWidth: true
        Layout.preferredHeight: 120
        padding: 1

        ScrollView {
            anchors.fill: parent
            clip: true

            TextArea {
                id: history

                objectName: "eventLog"
                readOnly: true
            }

        }

    }

}
