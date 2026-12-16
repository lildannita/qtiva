import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// A page of one area. It scrolls vertically, sections wrap their items: a page fits a phone.
Item {
    id: root

    property var log
    // Playback sets values through properties (setValue, selectItem), so pages log property
    // changes, not user-only signals. ready skips the changes made while the page is created.
    property bool ready: false
    default property alias content: column.data

    function report(source, event) {
        if (ready)
            log.add(source, event);

    }

    Component.onCompleted: Qt.callLater(function() {
        root.ready = true;
    })

    ScrollView {
        id: scroll

        anchors.fill: parent
        padding: 8
        clip: true
        contentWidth: availableWidth
        contentHeight: column.implicitHeight

        ColumnLayout {
            id: column

            width: scroll.availableWidth
            spacing: 8
        }

    }

}
