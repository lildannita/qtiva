import QtQuick 2.15
import QtQuick.Controls 2.15

// A delegate of its own file with required properties, as apps write a row of a list of
// downloads. The state is a QML enum: scripts give it as a number.
SwipeDelegate {
    enum State {
        Queued,
        Running,
        Finished
    }

    required property int index
    required property string downloadItemName
    required property int downloadItemState
    required property int downloadItemProgress
    required property bool downloadItemPinned

    width: ListView.view.width
    text: downloadItemName + " " + downloadItemProgress + "%"
    // An enum property of a Qt type, for conditions with a key name
    display: downloadItemPinned ? AbstractButton.TextUnderIcon : AbstractButton.TextOnly
}
