import QtQuick

// Pinselprobe aus Schichten: eine Scheibe, die Lage um Lage auf ihre Groesse waechst.
Item {
    id: root
    property color tint: Theme.ink
    property real size: 40        // Durchmesser in Pixeln
    property bool wiping: false   // Abwischen: nur Umrisse
    readonly property int layers: Math.floor(height / 5)
    implicitWidth: 96; implicitHeight: 96
    Repeater {
        model: root.layers
        Rectangle {
            id: strand
            required property int index
            readonly property real dy: Math.abs((index + 0.5) * 5 - root.layers * 2.5)
            readonly property real wide: root.size / 2 > dy ? 2 * Math.sqrt(root.size * root.size / 4 - dy * dy) : 0
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.height - (index + 1) * 5
            width: wide; height: 4; radius: 2
            visible: width > 1
            color: root.wiping ? "transparent" : root.tint
            border { width: root.wiping ? 1.5 : Theme.contrast(Theme.paper) === Theme.contrast(root.tint) ? 1 : 0; color: root.wiping ? Theme.soft : Theme.line }
            Behavior on width { enabled: !App.calm; SpringAnimation { spring: 3.5 + strand.index * 0.12; damping: 0.2 } }
            Behavior on color { enabled: !App.calm; SequentialAnimation { PauseAnimation { duration: strand.index * 16 } ColorAnimation { duration: 90 } } }
        }
    }
}
