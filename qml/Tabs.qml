import QtQuick
import QtQuick.Templates as T

// Umschalter, bei dem das Filament unter den gewaehlten Namen fliesst.
Item {
    id: root
    property var names: []
    property int at: 0
    property color tone: Theme.ink
    implicitHeight: 38
    Rectangle { anchors.fill: parent; radius: height / 2; color: Theme.wash }
    Rectangle {
        readonly property real cell: root.width / Math.max(1, root.names.length)
        // Vorder- und Hinterkante laufen verschieden schnell, dadurch zieht sich der Tropfen.
        property real head: root.at
        property real tail: root.at
        Behavior on head { enabled: !App.calm; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on tail { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.3; epsilon: 0.002 } }
        x: Math.min(head, tail) * cell; width: (Math.abs(head - tail) + 1) * cell
        height: parent.height; radius: height / 2; color: root.tone
    }
    Row {
        Repeater {
            model: root.names
            T.Button {
                id: tab
                required property string modelData
                required property int index
                width: root.width / root.names.length; height: root.height
                Accessible.name: modelData; Accessible.checked: root.at === index
                onClicked: root.at = index
                contentItem: Text { text: tab.modelData; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: root.at === tab.index ? Theme.contrast(root.tone) : Theme.ink; font { family: Theme.body; pixelSize: 15; weight: 650; underline: tab.visualFocus } }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }
}
