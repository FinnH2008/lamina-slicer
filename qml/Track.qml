import QtQuick
import QtQuick.Templates as T

// Regler als Filament: links vom Griff liegt Material.
T.Slider {
    id: root
    property color tone: Theme.ink
    implicitHeight: 34
    implicitWidth: 180
    background: Item {
        Rectangle { y: root.height / 2 - 2; width: parent.width; height: 4; radius: 2; color: root.tone; opacity: 0.2 }
        Rectangle { y: root.height / 2 - 4; width: root.visualPosition * parent.width; height: 8; radius: 4; color: root.tone }
    }
    handle: Rectangle {
        x: root.visualPosition * (root.width - width)
        y: root.height / 2 - height / 2
        width: 24; height: root.pressed ? 18 : 24; radius: 12
        color: Theme.paper
        border { width: root.visualFocus ? 5 : 4; color: root.tone }
        Behavior on height { enabled: !App.calm; SpringAnimation { spring: 6; damping: 0.25 } }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
