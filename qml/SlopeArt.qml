import QtQuick

// Schnitt durch eine Schraege. mode 0: Stufen, 1: die Duese folgt der Form, 2: glatt ueberzogen.
// Bei 2 faehrt die Duese trocken hinauf und druckt auf dem Rueckweg eine glatte Haut darueber.
Canvas {
    id: root
    property int mode: 0
    property real t: 0
    property bool lively: true
    property color fill: App.slotList[0].color
    readonly property int steps: 7
    property real bend: mode === 1 ? 1 : 0
    Behavior on bend { enabled: !App.calm; NumberAnimation { duration: 420; easing.type: Easing.InOutCubic } }
    onBendChanged: requestPaint()
    onTChanged: requestPaint()
    onFillChanged: requestPaint()
    onModeChanged: { t = App.calm ? 1 : 0; if (lively && !App.calm) loop.restart(); requestPaint() }
    onVisibleChanged: if (visible) requestPaint()
    Accessible.role: Accessible.Graphic
    Accessible.name: ["Schräge mit Stufen", "Schräge mit geneigten Stufen", "Schräge mit glatter Haut"][mode]
    SequentialAnimation {
        id: loop
        running: root.visible && root.lively && !App.calm
        loops: Animation.Infinite
        NumberAnimation { target: root; property: "t"; from: 0; to: 1; duration: 4200; easing.type: Easing.InOutSine }
        PauseAnimation { duration: 1300 }
    }
    onPaint: {
        const g = getContext("2d"); g.reset()
        const w = width, n = steps, x0 = w * 0.05, x1 = w * 0.95, base = height * 0.94
        const h = height * 0.56 / n, tread = (x1 - x0) * 0.86 / n
        const dark = Qt.darker(fill, 1.22), light = Qt.lighter(fill, 1.28)
        // Hoehe der wahren Flaeche ueber dem Schnitt
        const slope = x => base - h - (x - x0) / tread * h // durch die Kanten der Stufen
        const top = x0 + (n - 1) * tread, skin = h * 0.22
        const up = Math.min(1, t * 2), down = Math.max(0, t * 2 - 1)
        const at = t < 0.5 ? x0 + (top - x0) * up : top - (top - x0) * down
        if (mode === 2 && down > 0) { // die Haut liegt hinter den Stufen, sichtbar bleibt, was sie auffuellt
            g.fillStyle = light; g.beginPath()
            g.moveTo(top + tread * 0.5, slope(top) - skin); g.lineTo(top, slope(top) - skin); g.lineTo(at, slope(at) - skin)
            g.lineTo(at, Math.min(base, slope(at) + h * 1.1)); g.lineTo(top, slope(top) + h * 0.9); g.lineTo(top + tread * 0.5, slope(top) + h * 0.9); g.closePath(); g.fill()
        }
        for (let i = 0; i < n; ++i) {
            const y = base - (i + 1) * h, a = x0 + i * tread
            g.fillStyle = i % 2 ? dark : fill
            g.beginPath()
            // Mit folgender Duese neigt sich die Stirn jeder Schicht zur Flaeche.
            g.moveTo(a + h * 0.35 * (1 - bend), y + h * bend * 0.92)
            g.lineTo(a + tread, y)
            g.lineTo(x1, y); g.lineTo(x1, y + h - 0.6); g.lineTo(a, y + h - 0.6)
            g.quadraticCurveTo(a - h * 0.2 * (1 - bend), y + h * 0.5, a + h * 0.35 * (1 - bend), y + h * bend * 0.92)
            g.fill()
        }
        const nozzle = (x, y) => {
            const k = Math.min(1, height / 180)
            g.fillStyle = Theme.ink; g.beginPath()
            g.moveTo(x - 6 * k, y); g.lineTo(x + 6 * k, y); g.lineTo(x + 17 * k, y - 13 * k); g.lineTo(x + 17 * k, y - 30 * k); g.lineTo(x - 17 * k, y - 30 * k); g.lineTo(x - 17 * k, y - 13 * k); g.closePath(); g.fill()
        }
        if (mode === 2) {
            // Pfeil zeigt die Fahrt
            if (!App.calm) {
                g.globalAlpha = t < 0.5 ? 0.35 : 0; g.strokeStyle = Theme.ink; g.lineWidth = 2; g.setLineDash([3, 3])
                g.beginPath(); g.moveTo(x0, slope(x0) - skin - 5); g.lineTo(at, slope(at) - skin - 5); g.stroke(); g.setLineDash([]); g.globalAlpha = 1
                if (t < 1) nozzle(at, slope(at) - skin - 1)
            }
        } else if (!App.calm && lively && t < 1) {
            // Schicht fuer Schicht: flach oder mit der Form
            const i = Math.min(n - 1, Math.floor(t * n)), f = t * n - i, a = x0 + i * tread
            const x = a + (i % 2 ? 1 - f : f) * tread, y = base - (i + 1) * h
            nozzle(x, y + bend * h * 0.92 * (1 - (x - a) / tread) - 1)
        }
    }
}
