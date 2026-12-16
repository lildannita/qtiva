import QtQuick 2.15
import QtQuick.Controls 2.15

// Paths: nothing inside this page has an objectName, so qtiva builds paths from types and
// indexes. Siblings of one type, nesting, and siblings added and removed while a script runs.
// The log names items by their text.
AreaPage {
    id: page

    objectName: "pathsArea"

    Section {
        title: qsTr("Siblings of one type")

        Repeater {
            model: 3

            Button {
                text: "Same " + (index + 1)
                onClicked: page.report(text, "clicked")
            }

        }

        TextField {
            placeholderText: "First field"
            onEditingFinished: page.report(placeholderText, "finished " + text)
        }

        TextField {
            placeholderText: "Second field"
            onEditingFinished: page.report(placeholderText, "finished " + text)
        }

        CheckBox {
            text: "Unnamed check"
            onCheckedChanged: page.report(text, checked ? "on" : "off")
        }

        Rectangle {
            width: 120
            height: 40
            border.width: 1

            Text {
                anchors.centerIn: parent
                text: "Unnamed area"
            }

            MouseArea {
                anchors.fill: parent
                onClicked: page.report("Unnamed area", "clicked")
            }

        }

    }

    Section {
        title: qsTr("Nesting")

        Item {
            width: nested.width + 20
            height: nested.height + 20

            Item {
                anchors.fill: parent

                Rectangle {
                    anchors.fill: parent
                    border.width: 1

                    Button {
                        id: nested

                        anchors.centerIn: parent
                        text: "Nested"
                        onClicked: page.report(text, "clicked")
                    }

                }

            }

        }

    }

    // Paths hold indexes at the moment of the action: once "Item 1" is removed, "Item 2" takes
    // its index
    Section {
        title: qsTr("Siblings added and removed")

        Button {
            text: "Add item"
            onClicked: {
                items.append({
                    "name": "Item " + (++items.lastNumber)
                });
                page.report(text, "added Item " + items.lastNumber);
            }
        }

        Button {
            text: "Remove first item"
            onClicked: {
                if (items.count === 0) {
                    page.report(text, "nothing to remove");
                    return ;
                }
                const name = items.get(0).name;
                items.remove(0);
                page.report(text, "removed " + name);
            }
        }

        Repeater {
            model: items

            Button {
                text: name
                onClicked: page.report(text, "clicked")
            }

        }

        // Numbers keep growing after removals, so every item has its own text
        ListModel {
            id: items

            property int lastNumber: 3

            ListElement {
                name: "Item 1"
            }

            ListElement {
                name: "Item 2"
            }

            ListElement {
                name: "Item 3"
            }

        }

    }

}
