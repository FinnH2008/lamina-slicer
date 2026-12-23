import QtQuick
import QtQuick.Templates as T

// Farbpunkt fuer eine Spule.
T.Button {
    id: root
    property color tint
    property bool on: false
    property string name
    implicitWidth: 38; implicitHeight: 38
    Accessible.name: name
    background: Rectangle {
        radius: 19; color: root.tint
        border { width: root.on ? 4 : root.visualFocus ? 3 : 1; color: Theme.ink }
        scale: root.on ? 1.08 : root.hovered ? 1.04 : 0.94
        Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
