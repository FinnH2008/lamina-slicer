import QtQuick
import Lamina

// Ein Druck, der Stueck fuer Stueck waechst. Jede Schicht behaelt die Farbe, mit der sie gedruckt wurde.
Item {
    id: root
    property real goal: 0            // 0 bis 1
    property color filament: "#2EC4D6"
    property color tone: Theme.ink
    property bool scan: false
    property bool done: false
    readonly property int count: 34
    property real built: goal * count
    property var colors: []
    property real head: 0
    property real wave: 0
    readonly property real step: height * 0.8 / count
    readonly property real floor: height * 0.93
    Behavior on built { enabled: !App.calm; NumberAnimation { duration: 1500; easing.type: Easing.InOutSine } }
    onBuiltChanged: {
        const n = Math.ceil(built)
        if (n === colors.length) return
        const c = colors.slice(0, n)
        while (c.length < n) c.push(String(filament))
        colors = c
    }
    onFilamentChanged: if (colors.length) { const c = colors.slice(); for (let i = Math.max(0, c.length - 8); i < c.length; ++i) c[i] = String(filament); colors = c; shake() }
    onDoneChanged: if (done) shake()
    function shake() { if (!App.calm) wobble.restart() }
    function shape(i) { const t = i / count; return width * (0.27 + 0.12 * Math.sin(t * 5.1 + 0.5) + 0.03 * Math.sin(t * 17)) }

    NumberAnimation { id: wobble; target: root; property: "wave"; from: 1; to: 0; duration: 1700; easing.type: Easing.OutQuad }
    SequentialAnimation on head {
        running: root.visible && !App.calm; loops: Animation.Infinite
        NumberAnimation { from: -1; to: 1; duration: 460; easing.type: Easing.InOutSine }
        NumberAnimation { from: 1; to: -1; duration: 460; easing.type: Easing.InOutSine }
    }
    HoverHandler { id: hover }
    TapHandler { onTapped: root.shake() }

    Rectangle { x: root.width * 0.06; y: root.floor; width: root.width * 0.88; height: 10; radius: 5; color: root.tone }
    Repeater {
        model: root.colors
        Rectangle {
            required property var modelData
            required property int index
            readonly property real part: index === Math.floor(root.built) ? Math.max(0.15, root.built - index) : 1
            // Der Zeiger schiebt die Schichten zur Seite, ein Klick laesst den Turm schwingen.
            readonly property real near: hover.hovered && !App.calm ? Math.exp(-Math.pow((y - hover.point.position.y) / 46, 2)) * Math.max(-1, Math.min(1, (root.width / 2 - hover.point.position.x) / 60)) * 26 : 0
            property real lean: near
            Behavior on lean { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.16; epsilon: 0.1 } }
            width: 2 * root.shape(index) * part; height: root.step - 1.5; radius: height / 2
            x: root.width / 2 - root.shape(index) + lean + Math.sin(index * 0.42 - root.wave * 22) * root.wave * index * 0.75
            y: root.floor - (index + 1) * root.step
            color: modelData
            Behavior on color { ColorAnimation { duration: Theme.ms(300) } }
        }
    }
    Item { // Duese
        readonly property bool busy: Math.abs(root.built - root.goal * root.count) > 0.01
        x: root.width / 2 + (busy ? root.head * root.shape(Math.floor(root.built)) : 0)
        y: root.floor - Math.ceil(root.built) * root.step - (busy ? 0 : 26)
        opacity: root.scan ? 0 : 1
        Behavior on y { enabled: !App.calm; NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }
        Rectangle { x: -19; y: -52; width: 38; height: 32; radius: 8; color: root.tone }
        Rectangle { x: -11; y: -22; width: 22; height: 12; radius: 2; color: root.tone }
        Rectangle { x: -4; y: -11; width: 8; height: 11; radius: 2; color: root.filament }
    }
    Item { // Blick der KI
        id: beam
        property real t: 0.5
        visible: opacity > 0; opacity: root.scan ? 1 : 0
        width: root.width
        y: root.floor - t * root.colors.length * root.step
        Behavior on opacity { NumberAnimation { duration: Theme.ms(300) } }
        SequentialAnimation on t {
            running: root.scan && root.visible && !App.calm; loops: Animation.Infinite
            NumberAnimation { from: 0; to: 1; duration: 2100; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1; to: 0; duration: 2100; easing.type: Easing.InOutSine }
        }
        Rectangle { y: -1.5; width: parent.width; height: 3; radius: 2; color: "#FFC83D" }
        Rectangle { y: -26; width: parent.width; height: 52; color: "#FFC83D"; opacity: 0.16 }
    }
}
