import QtQuick
import QtQuick.Shapes
import Lamina

// Dreieck aus Tempo, Schoenheit und Festigkeit. Die Kugel mischt stufenlos.
Item {
    id: root
    width: 440; height: width * 0.9
    readonly property point a: Qt.point(width * 0.5, height * 0.07)  // Schoenheit
    readonly property point b: Qt.point(width * 0.05, height * 0.89) // Tempo
    readonly property point c: Qt.point(width * 0.95, height * 0.89) // Festigkeit
    readonly property real tx: a.x * App.recipe.beauty + b.x * App.recipe.speed + c.x * App.recipe.strength
    readonly property real ty: a.y * App.recipe.beauty + b.y * App.recipe.speed + c.y * App.recipe.strength
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: "Mischung: Tempo " + pct(App.recipe.speed) + ", Schönheit " + pct(App.recipe.beauty) + ", Festigkeit " + pct(App.recipe.strength)

    function pct(v) { return Math.round(v * 100) + " %" }
    function set(x, y) {
        const d = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y)
        const u = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / d
        const v = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / d
        App.setMix(v, u, 1 - u - v)
    }
    Keys.onPressed: e => {
        const s = 0.05, m = App.recipe
        if (e.key === Qt.Key_Up) App.setMix(m.speed - s / 2, m.beauty + s, m.strength - s / 2)
        else if (e.key === Qt.Key_Left) App.setMix(m.speed + s, m.beauty - s / 2, m.strength - s / 2)
        else if (e.key === Qt.Key_Right) App.setMix(m.speed - s / 2, m.beauty - s / 2, m.strength + s)
        else if (e.key === Qt.Key_Down) App.setMix(m.speed + s / 2, m.beauty - s, m.strength + s / 2)
        else return
        e.accepted = true
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: Theme.ink; strokeColor: Theme.ink; strokeWidth: 44; joinStyle: ShapePath.RoundJoin
            startX: root.a.x; startY: root.a.y
            PathLine { x: root.b.x; y: root.b.y }
            PathLine { x: root.c.x; y: root.c.y }
            PathLine { x: root.a.x; y: root.a.y }
        }
        // Drei Straenge laufen von den Ecken zur Kugel, je dicker, desto mehr Anteil.
        ShapePath { strokeColor: "#FFC83D"; fillColor: "transparent"; strokeWidth: 2 + 16 * App.recipe.speed; capStyle: ShapePath.RoundCap; startX: root.b.x; startY: root.b.y; PathQuad { x: ball.cx; y: ball.cy; controlX: (root.b.x + ball.cx) / 2; controlY: Math.max(root.b.y, ball.cy) } }
        ShapePath { strokeColor: "#FF9BD2"; fillColor: "transparent"; strokeWidth: 2 + 16 * App.recipe.beauty; capStyle: ShapePath.RoundCap; startX: root.a.x; startY: root.a.y; PathQuad { x: ball.cx; y: ball.cy; controlX: root.a.x; controlY: (root.a.y + ball.cy) / 2 } }
        ShapePath { strokeColor: "#6FD3FF"; fillColor: "transparent"; strokeWidth: 2 + 16 * App.recipe.strength; capStyle: ShapePath.RoundCap; startX: root.c.x; startY: root.c.y; PathQuad { x: ball.cx; y: ball.cy; controlX: (root.c.x + ball.cx) / 2; controlY: Math.max(root.c.y, ball.cy) } }
    }
    component Corner: Column {
        property string name
        property real value
        property color tint
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: parent.name; color: Theme.ink; font { family: Theme.display; pixelSize: 21; weight: 700 } }
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.pct(parent.value); color: Theme.ink; font { family: Theme.body; pixelSize: 15 } }
    }
    Corner { x: root.a.x + 44; y: root.a.y - 26; name: "Schönheit"; value: App.recipe.beauty }
    Corner { x: root.b.x - 20; y: root.b.y + 28; name: "Tempo"; value: App.recipe.speed }
    Corner { x: root.c.x - width + 20; y: root.c.y + 28; name: "Festigkeit"; value: App.recipe.strength }

    Rectangle {
        id: ball
        property real cx: root.tx
        property real cy: root.ty
        Behavior on cx { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.26 } }
        Behavior on cy { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.26 } }
        x: cx - width / 2; y: cy - height / 2
        width: area.pressed ? 58 : 50; height: width; radius: width / 2
        color: App.slotList[0].color
        border { width: root.activeFocus ? 7 : 5; color: "white" }
        Behavior on width { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
    }
    MouseArea {
        id: area
        anchors { fill: parent; margins: -16 }
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        preventStealing: true
        onPressed: e => { root.forceActiveFocus(); root.set(e.x - 16, e.y - 16) }
        onPositionChanged: e => root.set(e.x - 16, e.y - 16)
    }
}
