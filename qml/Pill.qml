import QtQuick
import QtQuick.Templates as T

// Knopf, der beim Druecken wie weiches Filament nachgibt.
T.Button {
    id: root
    property color fill: Theme.ink
    property color ink: Theme.contrast(fill)
    property bool outline: false
    property bool big: false
    implicitWidth: label.implicitWidth + (big ? 56 : 32)
    implicitHeight: big ? 58 : 40
    hoverEnabled: true
    opacity: enabled ? 1 : 0.4
    Accessible.name: text
    transform: Scale {
        origin { x: root.width / 2; y: root.height }
        xScale: root.down ? 1.05 : 1
        yScale: root.down ? 0.86 : root.hovered ? 1.03 : 1
        Behavior on xScale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.22 } }
        Behavior on yScale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.22 } }
    }
    background: Rectangle {
        radius: height / 2
        color: root.outline ? "transparent" : root.fill
        border { width: root.outline ? 2 : 0; color: root.fill }
        Behavior on color { ColorAnimation { duration: Theme.ms(180) } }
        Rectangle {
            anchors { fill: parent; margins: -4 }
            radius: height / 2
            color: "transparent"
            border { width: 2; color: root.fill }
            visible: root.visualFocus
        }
    }
    contentItem: Text {
        id: label
        text: root.text
        color: root.outline ? root.fill : root.ink
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font { family: Theme.body; pixelSize: root.big ? 20 : 15; weight: 650 }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
