import QtQuick

// Gezeichnete Druckfehler. bad = 1 zeigt den Fehler, 0 das saubere Teil.
Canvas {
    id: root
    property string kind
    property real bad: 1
    property real t: 0
    property bool lively: false
    property color fill: App.slotList[0].color
    onBadChanged: requestPaint()
    onTChanged: requestPaint()
    onFillChanged: requestPaint()
    onKindChanged: requestPaint()
    Accessible.role: Accessible.Graphic
    NumberAnimation on t { running: root.lively && !App.calm; from: 0; to: 1; duration: 2600; loops: Animation.Infinite }
    onPaint: {
        const g = getContext("2d"); g.reset()
        const u = Math.min(width / 100, height / 70), b = bad, wob = Math.sin(t * 2 * Math.PI)
        g.translate(width / 2 - 50 * u, height / 2 - 35 * u); g.scale(u, u)
        const dark = Qt.darker(fill, 1.25), h = 4
        const bead = (x, y, w, c) => { if (w <= 0) return; g.fillStyle = c || fill; g.beginPath(); g.roundedRect(x, y, w, h - 0.4, 2, 2); g.fill() }
        const plate = () => { g.fillStyle = Theme.ink; g.beginPath(); g.roundedRect(6, 62, 88, 3.6, 1.8, 1.8); g.fill() }
        const line = (w, c) => { g.lineWidth = w; g.strokeStyle = c; g.lineCap = "round"; g.lineJoin = "round" }
        const rows = (n, x, w, f) => { for (let i = 0; i < n; ++i) f ? f(i, 62 - (i + 1) * h) : bead(x, 62 - (i + 1) * h, w, i % 2 ? dark : fill) }
        switch (kind) {
        case "faeden":
            rows(11, 14, 18); rows(11, 68, 18); line(0.9, fill)
            for (let i = 0; i < 6; ++i) { const y = 22 + i * 6.3, s = (5 + i % 3 * 3 + wob * (i % 2 ? 1.6 : -1.6)); g.globalAlpha = b; g.beginPath(); g.moveTo(31, y); g.bezierCurveTo(42, y + s, 58, y + s, 31 + 38 * b, y); g.stroke() }
            g.globalAlpha = 1; plate(); break
        case "haftung":
            g.save(); g.translate(50 + b * (12 + wob * 3), 62 - b * 5); g.rotate(b * (0.16 + 0.04 * wob)); g.translate(-50, -62); rows(7, 28, 44); g.restore(); plate(); break
        case "ecken":
            line(3.6, fill)
            for (let i = 0; i < 7; ++i) { const y = 60 - i * h, q = b * (9 + wob * 1.5) * (1 - i * 0.05); g.strokeStyle = i % 2 ? dark : fill; g.beginPath(); g.moveTo(16, y - q); g.quadraticCurveTo(28, y, 50, y); g.quadraticCurveTo(72, y, 84, y - q); g.stroke() }
            plate(); break
        case "fuss":
            rows(11, 0, 0, (i, y) => { const e = b * Math.max(0, 9 - i * 4.2) * (1 + 0.12 * wob); bead(30 - e, y, 40 + 2 * e, i % 2 ? dark : fill) }); plate(); break
        case "luecken":
            rows(11, 0, 0, (i, y) => { for (let k = 0; k < 7; ++k) { const miss = Math.abs(Math.sin(i * 7.1 + k * 3.7)); bead(24 + k * 7.6, y, 7.8 * (1 - b * (miss > 0.45 ? 0.75 : 0.1)), i % 2 ? dark : fill) } }); plate(); break
        case "geister":
            bead(0, 0, 0); g.fillStyle = fill; g.beginPath(); g.roundedRect(22, 14, 56, 48, 3, 3); g.fill()
            for (let i = 0; i < 7; ++i) { line(1.8, dark); g.globalAlpha = b * (1 - i * 0.13); const x = 34 + i * 6 + wob; g.beginPath(); g.moveTo(x, 18); for (let y = 18; y <= 58; y += 4) g.lineTo(x + Math.sin(y * 0.4 + t * 6.28) * 0.8, y); g.stroke() }
            g.globalAlpha = 1; line(1.4, Theme.ink); g.beginPath(); g.moveTo(28, 18); g.lineTo(28, 58); g.stroke(); plate(); break
        case "decke":
            g.fillStyle = dark; g.beginPath(); g.roundedRect(20, 8, 60, 54, 5, 5); g.fill(); line(4.4, fill)
            for (let i = 0; i < 9; ++i) { const y = 13.5 + i * 5.4; g.beginPath(); for (let x = 25; x <= 75; x += 1) { const hole = Math.sin(x * 0.42 + i * 0.6) * Math.sin(i * 1.4 + 0.6) > 0.5 && b > 0.02; const gap = hole ? b * 6 : 0; if (gap > 2.4 + 0.5 * wob) g.moveTo(x + 1, y); else g.lineTo(x, y) } g.stroke() }
            break
        case "risse":
            rows(11, 0, 0, (i, y) => { const up = i > 6 ? b * (5 + wob) : i > 3 ? b * 1.6 : 0; bead(30, y - up, 40, i % 2 ? dark : fill) })
            plate(); break
        case "naht":
            rows(11, 26, 48); for (let i = 0; i < 11; ++i) { g.fillStyle = dark; const q = b * (2.2 + Math.abs(Math.sin(i * 2.3)) * 1.8 + 0.4 * wob); g.beginPath(); g.ellipse(52 + Math.sin(i * 1.7) * b * 1.5 - q, 60 - i * h - q, 2 * q, 2 * q); g.fill() } plate(); break
        case "stuetzen":
            rows(11, 16, 16); for (let i = 0; i < 3; ++i) bead(16, 14 - i * 0 + i * h, 66, i % 2 ? dark : fill)
            line(2.6, Theme.soft); { const y = 27 + (1 - b) * 5; g.beginPath(); g.moveTo(62, 61); g.lineTo(62, 46); g.lineTo(50, y); g.moveTo(62, 46); g.lineTo(62, y); g.moveTo(62, 46); g.lineTo(76, y); g.stroke() }
            if (b > 0.3) { line(1.2, Theme.bad); for (let i = 0; i < 3; ++i) { g.beginPath(); g.arc([50, 62, 76][i], 27, 3 + wob * 0.6, 0, 6.3); g.stroke() } } plate(); break
        case "haengen":
            rows(10, 12, 14); rows(10, 74, 14); line(3.4, fill)
            for (let i = 0; i < 4; ++i) { const s = b * (24 - i * 5 + wob * 2); g.strokeStyle = i % 2 ? dark : fill; g.beginPath(); g.moveTo(13, 20 - i * h); g.lineTo(26, 20 - i * h); g.quadraticCurveTo(50, 20 - i * h + s, 74, 20 - i * h); g.lineTo(87, 20 - i * h); g.stroke() } plate(); break
        default: { // masse
            g.fillStyle = fill; g.beginPath(); g.roundedRect(8, 10, 50, 50, 5, 5); g.fill(); const q = 15 - b * 4.5
            g.fillStyle = Qt.rgba(1, 1, 1, 1); g.beginPath(); g.ellipse(33 - q, 35 - q, 2 * q, 2 * q); g.fill()
            line(1.3, Theme.ink); for (let i = 0; i < 16; ++i) { const a = i * Math.PI / 8; g.beginPath(); g.arc(33, 35, 14, a, a + 0.22); g.stroke() }
            g.fillStyle = Theme.ink; const x = 78 - (1 - b) * 45 - b * 4 * (1 + wob); g.beginPath(); g.ellipse(x - 13.4, 35 - 13.4, 26.8, 26.8); g.fill() }
        }
    }
}
