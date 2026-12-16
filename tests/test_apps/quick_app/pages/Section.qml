import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// A titled group whose items wrap onto the next line on a narrow screen
GroupBox {
    default property alias content: flow.data
    // For items created at run time
    readonly property alias items: flow

    Layout.fillWidth: true

    Flow {
        id: flow

        width: parent.width
        spacing: 8
    }

}
