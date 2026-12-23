import QtQuick

// Grundkoerper als kleiner, sich drehender Drahtkoerper.
Canvas {
    id: root
    property string kind
    property bool lively: false
    property real turn: 0.5
    property color fill: App.slotList[0].color
    onTurnChanged: requestPaint()
    onFillChanged: requestPaint()
    NumberAnimation on turn { running: root.lively && !App.calm; from: 0.5; to: 0.5 + 2 * Math.PI; duration: 3200; loops: Animation.Infinite }
    onPaint: {
        const g = getContext("2d"); g.reset()
        g.translate(width / 2, height / 2)
        const r = width * 0.34, k = 0.36, a = turn
        g.lineWidth = 2; g.lineJoin = "round"; g.strokeStyle = Theme.ink; g.fillStyle = fill
        const oval = (y, q, solid) => { g.beginPath(); g.ellipse(-q, y - q * k, 2 * q, 2 * q * k); if (solid) g.fill(); g.stroke() }
        const poly = pts => { g.beginPath(); pts.forEach((p, i) => i ? g.lineTo(p[0], p[1]) : g.moveTo(p[0], p[1])); g.closePath(); g.fill(); g.stroke() }
        if (kind === "wuerfel" || kind === "schild") {
            const w = kind === "schild" ? r * 1.25 : r, d = kind === "schild" ? 0.45 : 1, h = kind === "schild" ? 0.35 * r : 0.72 * r
            const c = [[-1, -d], [1, -d], [1, d], [-1, d]].map(p => [(p[0] * Math.cos(a) - p[1] * Math.sin(a)) * w * 0.8, (p[0] * Math.sin(a) + p[1] * Math.cos(a)) * w * 0.8 * k])
            for (let i = 0; i < 4; ++i) { const p = c[i], q = c[(i + 1) % 4]; if (q[0] < p[0]) poly([[p[0], p[1] - h], [q[0], q[1] - h], [q[0], q[1] + h], [p[0], p[1] + h]]) }
            poly(c.map(p => [p[0], p[1] - h]))
            if (kind === "schild") { g.fillStyle = Theme.ink; g.font = "bold " + Math.round(r * 0.8) + "px sans-serif"; g.textAlign = "center"; g.fillText("Abc", 0, -h + r * 0.24 + Math.sin(a * 2) * 2) }
        } else if (kind === "zylinder") {
            oval(r * 0.75, r * 0.8, true); g.fillRect(-r * 0.8, -r * 0.75, r * 1.6, r * 1.5)
            g.beginPath(); g.moveTo(-r * 0.8, -r * 0.75); g.lineTo(-r * 0.8, r * 0.75); g.moveTo(r * 0.8, -r * 0.75); g.lineTo(r * 0.8, r * 0.75); g.stroke()
            oval(-r * 0.75 + Math.sin(a) * 3, r * 0.8, true)
        } else if (kind === "kegel") {
            oval(r * 0.75, r * 0.9, true); poly([[-r * 0.9, r * 0.75], [Math.sin(a) * 5, -r], [r * 0.9, r * 0.75]])
        } else if (kind === "kugel") {
            g.beginPath(); g.ellipse(-r, -r, 2 * r, 2 * r); g.fill(); g.stroke()
            for (let i = 0; i < 3; ++i) { const q = r * Math.abs(Math.cos(a + i * Math.PI / 3)); g.lineWidth = 1; g.beginPath(); g.ellipse(-q, -r, 2 * q, 2 * r); g.stroke() }
        } else if (kind === "ring") {
            const t = 0.35 + 0.45 * Math.abs(Math.sin(a)); g.lineWidth = r * 0.5; g.beginPath(); g.ellipse(-r * 0.8, -r * 0.8 * t, r * 1.6, r * 1.6 * t); g.stroke()
            g.strokeStyle = fill; g.lineWidth = r * 0.5 - 4; g.stroke()
        } else {
            g.rotate(Math.sin(a) * 0.25)
            for (const [c, w] of [[Theme.ink, r * 0.5], [fill, r * 0.5 - 4]]) {
                g.strokeStyle = c; g.lineWidth = w; g.lineCap = "round"; g.beginPath()
                g.arc(0, -r * 0.48, r * 0.48, -Math.PI * 0.1, Math.PI * 0.5, true)
                g.arc(0, r * 0.48, r * 0.48, -Math.PI * 0.5, Math.PI * 0.9, false); g.stroke()
            }
        }
    }
}
