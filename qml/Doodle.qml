import QtQuick
import Lamina

// Eine Duese zieht unter der Ueberschrift eine Filamentraupe und druckt sie immer wieder neu.
Item {
    id: root
    property real t: 1
    property real phase: 0
    property int style: 0
    function play() { if (!App.calm) { style = (style + 1) % 3; cycle.restart() } }
    Component.onCompleted: play()
    SequentialAnimation {
        id: cycle
        NumberAnimation { target: root; property: "t"; from: 0; to: 1; duration: 3600; easing.type: Easing.InOutSine }
        PauseAnimation { duration: 3800 }
        ScriptAction { script: if (root.visible) root.play() }
    }
    onVisibleChanged: if (visible && !cycle.running) play()
    onTChanged: canvas.requestPaint()
    Canvas {
        id: canvas
        anchors { fill: parent; topMargin: -26; rightMargin: -20 }
        onWidthChanged: requestPaint()
        onPaint: {
            const g = getContext("2d"); g.reset()
            const w = root.width - 12, base = 26 + root.height / 2
            const at = x => { const q = x / w; return base + (root.style === 0 ? Math.sin(q * 34) * 9 : root.style === 1 ? Math.asin(Math.sin(q * 46)) * 6.5 : Math.sin(q * 60) * 9 * Math.sin(q * Math.PI)) }
            const end = root.t * w
            for (const [c, lw] of [[Theme.ink, 13], [App.slotList[0].color, 9.5]]) {
                g.strokeStyle = c; g.lineWidth = lw; g.lineCap = "round"; g.lineJoin = "round"; g.beginPath(); g.moveTo(8, at(0))
                for (let x = 0; x <= end; x += 3) g.lineTo(8 + x, at(x))
                g.stroke()
            }
            if (root.t < 1) {
                const x = 8 + end, y = at(end) - 5
                g.fillStyle = Theme.ink; g.beginPath(); g.moveTo(x - 4, y); g.lineTo(x + 4, y); g.lineTo(x + 11, y - 10); g.lineTo(x + 11, y - 26); g.lineTo(x - 11, y - 26); g.lineTo(x - 11, y - 10); g.closePath(); g.fill()
            }
        }
    }
}
