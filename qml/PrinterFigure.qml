import QtQuick

// Gezeichneter Drucker, der sich so bewegt wie das Original:
// CoreXY senkt das Bett, der MINI+ schiebt es vor und zurueck.
Item {
    id: root
    property string kinematics: "corexy"
    property color filament: "#FF5A36"
    property color line: Theme.ink
    property bool running: true
    property real progress: 0.55
    readonly property bool core: kinematics === "corexy"
    property real head: 0.5
    property real shift: 0
    width: 220; height: width

    SequentialAnimation on head {
        running: root.running && root.visible && !App.calm
        loops: Animation.Infinite
        NumberAnimation { to: 0.9; duration: 520; easing.type: Easing.InOutQuad }
        NumberAnimation { to: 0.1; duration: 700; easing.type: Easing.InOutQuad }
        NumberAnimation { to: 0.65; duration: 460; easing.type: Easing.InOutQuad }
        NumberAnimation { to: 0.3; duration: 380; easing.type: Easing.InOutQuad }
    }
    SequentialAnimation on shift {
        running: root.running && root.visible && !App.calm && !root.core
        loops: Animation.Infinite
        NumberAnimation { to: 1; duration: 610; easing.type: Easing.InOutQuad }
        NumberAnimation { to: -1; duration: 830; easing.type: Easing.InOutQuad }
        NumberAnimation { to: 0; duration: 420; easing.type: Easing.InOutQuad }
    }

    readonly property real u: width / 100
    // Rahmen
    Rectangle {
        visible: root.core
        x: 8 * root.u; y: 6 * root.u; width: 84 * root.u; height: 88 * root.u; radius: 8 * root.u
        color: Theme.paper; border { width: 3 * root.u; color: root.line }
    }
    Rectangle { visible: !root.core; x: 10 * root.u; y: 8 * root.u; width: 12 * root.u; height: 80 * root.u; radius: 3 * root.u; color: root.line }
    Rectangle { visible: !root.core; x: 6 * root.u; y: 86 * root.u; width: 86 * root.u; height: 8 * root.u; radius: 3 * root.u; color: root.line }

    readonly property real layers: 9
    readonly property real built: Math.max(1, Math.round(progress * layers))
    readonly property real nozzleY: core ? 34 : 76 - built * 4.4
    readonly property real bedY: core ? nozzleY + built * 4.4 : 76
    // Achse
    Rectangle {
        x: (root.core ? 13 : 16) * root.u; width: (root.core ? 74 : 72) * root.u
        y: (root.nozzleY - 17) * root.u; height: 3 * root.u; radius: height / 2; color: root.line
        Behavior on y { NumberAnimation { duration: Theme.ms(400); easing.type: Easing.OutCubic } }
    }
    // Bett und Werkstueck
    Item {
        x: root.shift * 6 * root.u
        y: root.bedY * root.u
        width: parent.width
        Behavior on y { NumberAnimation { duration: Theme.ms(400); easing.type: Easing.OutCubic } }
        Rectangle { x: 22 * root.u; width: 56 * root.u; height: 4 * root.u; radius: 2 * root.u; color: root.line }
        Repeater {
            model: root.built
            Rectangle {
                required property int index
                readonly property real w: 30 + 7 * Math.sin(index * 0.75)
                x: (50 - w / 2) * root.u; y: -(index + 1) * 4.4 * root.u
                width: w * root.u; height: 4 * root.u; radius: height / 2
                color: root.filament
            }
        }
    }
    // Duese
    Item {
        x: (32 + root.head * 36) * root.u
        y: root.nozzleY * root.u
        Behavior on y { NumberAnimation { duration: Theme.ms(400); easing.type: Easing.OutCubic } }
        Rectangle { x: -7 * root.u; y: -20 * root.u; width: 14 * root.u; height: 13 * root.u; radius: 3 * root.u; color: root.line }
        Rectangle { x: -4 * root.u; y: -8 * root.u; width: 8 * root.u; height: 4 * root.u; color: root.line }
        Rectangle { x: -1.6 * root.u; y: -4.5 * root.u; width: 3.2 * root.u; height: 4.5 * root.u; color: root.filament }
    }
}
