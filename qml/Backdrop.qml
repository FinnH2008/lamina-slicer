import QtQuick
import Lamina

// Bewegter Hintergrund. Steht im ruhigen Modus still.
ShaderEffect {
    id: root
    property string page: "start"
    readonly property var order: ["start", "platte", "material", "rezept", "vorschau", "drucken", "feinschliff", "doktor", "werkstatt"]
    readonly property var strength: [0.13, 0.1, 0.09, 0.17, 0.12, 0.13, 0.26, 0.13, 0.11]
    property real time: 8
    property real kind: 0
    property real grow: 1
    property vector2d size: Qt.vector2d(width, height)
    property vector2d mouse: Qt.vector2d(px, py)
    property real px: -900
    property real py: -900
    property color ink: "#17191F"
    blending: true
    fragmentShader: "qrc:/shader/backdrop.frag.qsb"
    Behavior on px { enabled: !App.calm; SmoothedAnimation { velocity: -1; duration: 380 } }
    Behavior on py { enabled: !App.calm; SmoothedAnimation { velocity: -1; duration: 380 } }

    function apply() {
        const i = Math.max(0, order.indexOf(page)), on = Theme.pages[page].on
        kind = i
        ink = Qt.rgba(on.r ?? Qt.color(on).r, Qt.color(on).g, Qt.color(on).b, strength[i])
    }
    Component.onCompleted: apply()
    onPageChanged: if (App.calm) apply(); else swap.restart()
    SequentialAnimation {
        id: swap
        NumberAnimation { target: root; property: "opacity"; to: 0; duration: 140 }
        PauseAnimation { duration: 330 }
        ScriptAction { script: { root.apply(); root.grow = 0; root.opacity = 1 } }
        NumberAnimation { target: root; property: "grow"; to: 1; duration: 1300; easing.type: Easing.InOutSine }
    }
    FrameAnimation { running: !App.calm && root.visible && Qt.application.state === Qt.ApplicationActive; onTriggered: root.time += Math.min(0.05, frameTime) }
}
