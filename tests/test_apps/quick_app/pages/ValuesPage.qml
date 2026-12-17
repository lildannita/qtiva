import QtQuick 2.15
import QtQuick.Controls 2.15

// Values: sliders, range slider, dial, scroll bar, tumbler, spin box, combo box, tab bar and
// swipe view.
// Commands: setValue, changeValue, selectItem, selectTabItem, wheelEvent.
AreaPage {
    id: page

    objectName: "valuesArea"

    Section {
        objectName: "valuesSlidersGroup"
        title: qsTr("Sliders")

        Column {
            objectName: "valuesSliderColumn"
            spacing: 4

            Label {
                text: "Slider: " + slider.value
            }

            Slider {
                id: slider

                objectName: "valuesSlider"
                from: 0
                to: 100
                stepSize: 1
                onValueChanged: page.report(slider, "value " + value)
            }

        }

        Column {
            objectName: "valuesVerticalSliderColumn"
            spacing: 4

            Label {
                text: "Vertical slider: " + verticalSlider.value
            }

            Slider {
                id: verticalSlider

                objectName: "valuesVerticalSlider"
                orientation: Qt.Vertical
                height: 120
                from: 0
                to: 100
                stepSize: 1
                onValueChanged: page.report(verticalSlider, "value " + value)
            }

        }

        Column {
            objectName: "valuesRangeSliderColumn"
            spacing: 4

            Label {
                text: "Range slider: " + rangeSlider.first.value.toFixed(2) + " - " + rangeSlider.second.value.toFixed(2)
            }

            RangeSlider {
                id: rangeSlider

                objectName: "valuesRangeSlider"
                from: 0
                to: 100
                stepSize: 1
                first.value: 25
                second.value: 75
                first.onValueChanged: page.report(rangeSlider, "range " + first.value + "-" + second.value)
                second.onValueChanged: page.report(rangeSlider, "range " + first.value + "-" + second.value)
            }

        }

        Column {
            objectName: "valuesDialColumn"
            spacing: 4

            Label {
                text: "Dial: " + dial.value
            }

            Dial {
                id: dial

                objectName: "valuesDial"
                from: 0
                to: 100
                stepSize: 1
                onValueChanged: page.report(dial, "value " + value)
            }

        }

        Column {
            objectName: "valuesScrollBarColumn"
            spacing: 4

            Label {
                text: "Scroll bar: " + scrollBar.position.toFixed(2)
            }

            ScrollBar {
                id: scrollBar

                objectName: "valuesScrollBar"
                orientation: Qt.Horizontal
                width: 200
                size: 0.2
                policy: ScrollBar.AlwaysOn
                onPositionChanged: page.report(scrollBar, "position " + position.toFixed(2))

                background: Rectangle {
                    color: scrollBar.palette.base
                    border.color: scrollBar.palette.mid
                }

            }

        }

    }

    Section {
        objectName: "valuesPickersGroup"
        title: qsTr("Tumbler, spin box and combo box")

        Column {
            objectName: "valuesTumblerColumn"
            spacing: 4

            Label {
                text: "Tumbler: " + tumbler.currentIndex
            }

            Tumbler {
                id: tumbler

                objectName: "valuesTumbler"
                height: 120
                model: 10
                onCurrentIndexChanged: page.report(tumbler, "index " + currentIndex)
            }

        }

        Column {
            objectName: "valuesSpinColumn"
            spacing: 4

            Label {
                text: "Spin box: " + spin.value
            }

            SpinBox {
                id: spin

                objectName: "valuesSpin"
                from: 0
                to: 100
                value: 50
                onValueChanged: page.report(spin, "value " + value)
            }

        }

        Column {
            objectName: "valuesComboColumn"
            spacing: 4

            Label {
                text: "Combo box: " + combo.currentText
            }

            ComboBox {
                id: combo

                objectName: "valuesCombo"
                model: ["Red", "Green", "Blue"]
                onCurrentIndexChanged: page.report(combo, "selected " + model[currentIndex])
            }

        }

    }

    Section {
        objectName: "valuesPagesGroup"
        title: qsTr("Tab bar and swipe view")

        TabBar {
            id: tabBar

            objectName: "valuesTabBar"
            onCurrentIndexChanged: page.report(tabBar, "tab " + currentItem.text)

            TabButton {
                objectName: "valuesTabOne"
                text: qsTr("One")
                width: implicitWidth
            }

            TabButton {
                objectName: "valuesTabTwo"
                text: qsTr("Two")
                width: implicitWidth
            }

            TabButton {
                objectName: "valuesTabThree"
                text: qsTr("Three")
                width: implicitWidth
            }

        }

        Column {
            width: 250

            SwipeView {
                id: swipe

                objectName: "valuesSwipe"
                width: parent.width
                height: 80
                clip: true
                currentIndex: indicator.currentIndex
                onCurrentIndexChanged: page.report(swipe, "page " + (currentIndex + 1))

                Label {
                    objectName: "valuesSwipeOne"
                    text: qsTr("First page")
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                Label {
                    objectName: "valuesSwipeTwo"
                    text: qsTr("Second page")
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                Label {
                    objectName: "valuesSwipeThree"
                    text: qsTr("Third page")
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

            }

            PageIndicator {
                id: indicator

                objectName: "valuesPageIndicator"
                anchors.horizontalCenter: parent.horizontalCenter
                count: swipe.count
                currentIndex: swipe.currentIndex
                interactive: true
            }

        }

    }

}
