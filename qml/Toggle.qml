import QtQuick
import QtQuick.Templates as T

T.Switch {
    id: root
    property color tone: Theme.ink
    property color textColor: Theme.ink
    implicitHeight: 32
    implicitWidth: 52 + (text ? label.implicitWidth + 10 : 0)
    Accessible.name: text
    indicator: Rectangle {
        width: 52; height: 30; radius: 15
        anchors.verticalCenter: parent.verticalCenter
        color: root.checked ? root.tone : "transparent"
        border { width: 2; color: root.visualFocus ? "#4C7DFF" : root.tone }
        Behavior on color { ColorAnimation { duration: Theme.ms(160) } }
        Rectangle {
            // Der Tropfen zieht sich beim Umschalten lang.
            readonly property bool moving: Math.abs(x - (root.checked ? 27 : 5)) > 2
            x: root.checked ? 27 : 5
            y: 5
            width: moving ? 26 : 20; height: 20; radius: 10
            color: root.checked ? Theme.contrast(root.tone) : root.tone
            Behavior on x { enabled: !App.calm; SpringAnimation { spring: 6; damping: 0.32 } }
            Behavior on width { NumberAnimation { duration: Theme.ms(90) } }
        }
    }
    contentItem: Text {
        id: label
        text: root.text
        leftPadding: 62
        color: root.textColor
        verticalAlignment: Text.AlignVCenter
        font { family: Theme.body; pixelSize: 15 }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
