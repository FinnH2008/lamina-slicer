import QtQuick
import QtQuick.Templates as T
import Lamina

// Duese und Druckplatte auswaehlen. Steht in der Einrichtung und im Blatt "Ausstattung".
Column {
    id: root
    property color tone: Theme.ink
    property bool tight: false
    readonly property var hw: App.hardware
    readonly property var tipNow: hw.tips.find(k => k.id === hw.tip)
    readonly property var plateNow: hw.plates.find(k => k.id === hw.plate)
    spacing: tight ? 8 : 12

    Label { strong: true; color: root.tone; text: "Düse" }
    Row {
        spacing: 6
        Repeater {
            model: root.hw.sizes
            T.Button {
                id: size
                required property real modelData
                readonly property bool on: Math.abs(root.hw.nozzle - modelData) < 0.001
                width: Math.min(68, (root.width - 42) / 8); height: root.tight ? 62 : 72
                Accessible.name: Theme.de(modelData, modelData === 0.25 ? 2 : 1) + " Millimeter"; Accessible.checked: on
                onClicked: App.setHardware(modelData, root.hw.tip, root.hw.plate)
                background: Rectangle { radius: 14; color: size.on ? root.tone : "transparent"; border { width: size.visualFocus ? 4 : 2; color: root.tone } Behavior on color { ColorAnimation { duration: Theme.ms(180) } } }
                contentItem: Item {
                    // Das Loch in passender Groesse
                    Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: (root.tight ? 21 : 25) - height / 2; width: 4 + size.modelData * 24; height: width; radius: width / 2; color: size.on ? App.slotList[0].color : root.tone; scale: size.hovered ? 1.15 : 1; Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.18 } } }
                    Text { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 6 } text: Theme.de(size.modelData, size.modelData === 0.25 ? 2 : 1); color: size.on ? Theme.contrast(root.tone) : root.tone; font { family: Theme.body; pixelSize: 15; weight: 650 } }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: root.hw.tips
            Pill { required property var modelData; readonly property bool on: root.hw.tip === modelData.id; height: 38; fill: root.tone; outline: !on; text: modelData.name; Accessible.checked: on; onClicked: App.setHardware(root.hw.nozzle, modelData.id, root.hw.plate) }
        }
    }
    Label { width: parent.width; color: root.tone; text: root.tipNow.line }

    Label { strong: true; topPadding: root.tight ? 0 : 6; color: root.tone; text: "Druckplatte" }
    Row {
        spacing: 8
        Repeater {
            model: root.hw.plates
            T.Button {
                id: sheet
                required property var modelData
                readonly property bool on: root.hw.plate === modelData.id
                width: Math.min(124, (root.width - 32) / 5); height: root.tight ? 86 : 104
                Accessible.name: modelData.name; Accessible.checked: on
                onClicked: App.setHardware(root.hw.nozzle, root.hw.tip, modelData.id)
                y: on && !root.tight ? -3 : 0
                background: Rectangle { radius: 14; color: sheet.on ? root.tone : "transparent"; border { width: sheet.visualFocus ? 4 : 2; color: root.tone } Behavior on color { ColorAnimation { duration: Theme.ms(180) } } }
                contentItem: Item {
                    NozzleArt { x: 8; y: 8; width: parent.width - 16; height: root.tight ? 34 : 48; plateOnly: true; plate: sheet.modelData.id }
                    Text { x: 6; width: parent.width - 12; anchors { bottom: parent.bottom; bottomMargin: 6 } horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; lineHeight: 0.92; text: sheet.modelData.name; color: sheet.on ? Theme.contrast(root.tone) : root.tone; font { family: Theme.body; pixelSize: 14; weight: 650 } }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }
    Label { width: parent.width; color: root.tone; text: root.plateNow.line }
}
