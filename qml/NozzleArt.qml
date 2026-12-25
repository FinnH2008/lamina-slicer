import QtQuick

// Die eingebaute Duese legt eine Bahn auf die eingelegte Platte. Oeffnung, Metall und Oberflaeche stimmen mit der Auswahl ueberein.
Canvas {
    id: root
    property real bore: App.hardware.nozzle
    property string tip: App.hardware.tip
    property string plate: App.hardware.plate
    property color filament: App.slotList[0].color
    property bool lively: true
    property bool plateOnly: false
    property real t: 0.62
    property real shown: bore
    property color metal: ({ brass: "#D8A23A", hardened: "#565C68", copper: "#C8683A" })[tip]
    Behavior on shown { enabled: !App.calm; SpringAnimation { spring: 3; damping: 0.2; epsilon: 0.002 } }
    Behavior on metal { ColorAnimation { duration: Theme.ms(320) } }
    onShownChanged: requestPaint()
    onMetalChanged: requestPaint()
    onPlateChanged: requestPaint()
    onFilamentChanged: requestPaint()
    onTChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    Accessible.role: Accessible.Graphic
    Accessible.ignored: plateOnly
    Accessible.name: "Düse mit " + Theme.de(bore, 2) + " Millimetern"
    SequentialAnimation on t {
        running: root.visible && root.lively && !root.plateOnly && !App.calm; loops: Animation.Infinite
        NumberAnimation { from: 0; to: 1; duration: 5200; easing.type: Easing.InOutSine }
        PauseAnimation { duration: 700 }
    }
    onPaint: {
        const g = getContext("2d"); g.reset()
        const w = width, h = height, rnd = i => { const v = Math.sin(i * 127.1) * 43758.5453; return v - Math.floor(v) }
        // Platte
        const deep = plateOnly ? h : Math.min(74, h * 0.2), y0 = h - deep, r = plateOnly ? 8 : 12
        g.save(); g.beginPath(); g.roundedRect(0, y0, w, deep, r, r); g.clip()
        const base = { textured: "#C79A4B", smooth: "#D9A85A", satin: "#C9A56A", effect: "#20232B", cool: "#7FB9B4" }[plate]
        g.fillStyle = base; g.fillRect(0, y0, w, deep)
        if (plate === "textured") {
            for (let i = 0; i < w * deep / 26; ++i) { g.fillStyle = rnd(i) > 0.5 ? "#E3BC74" : "#9C7430"; g.fillRect(rnd(i + 0.3) * w, y0 + rnd(i + 0.7) * deep, 2, 2) }
        } else if (plate === "satin") {
            for (let i = 0; i < w * deep / 60; ++i) { g.fillStyle = rnd(i) > 0.5 ? "#D3B27B" : "#BD985B"; g.fillRect(rnd(i + 0.3) * w, y0 + rnd(i + 0.7) * deep, 1.4, 1.4) }
        } else if (plate === "smooth") {
            const s = (plateOnly ? 0.4 : t) * w
            const shine = g.createLinearGradient(s - 60, y0, s + 60, y0 + deep); shine.addColorStop(0, "#00FFFFFF"); shine.addColorStop(0.5, "#A0FFFFFF"); shine.addColorStop(1, "#00FFFFFF")
            g.fillStyle = shine; g.fillRect(0, y0, w, deep)
        } else if (plate === "effect") {
            for (let row = 0; row * 9 < deep; ++row) for (let c = 0; c * 9 < w; ++c) {
                g.fillStyle = Qt.hsva(((c * 0.045 + row * 0.07 + (plateOnly ? 0 : t * 0.6)) % 1), 0.62, (row + c) % 2 ? 0.95 : 0.5, 1)
                g.fillRect(c * 9, y0 + row * 9, 8, 8)
            }
        } else {
            g.strokeStyle = "#D9F2EF"; g.lineWidth = 1.6
            for (let i = 0; i < w / 26; ++i) { const x = rnd(i) * w, y = y0 + rnd(i + 0.4) * deep; for (let k = 0; k < 3; ++k) { const a = k * Math.PI / 3; g.beginPath(); g.moveTo(x - 6 * Math.cos(a), y - 6 * Math.sin(a)); g.lineTo(x + 6 * Math.cos(a), y + 6 * Math.sin(a)); g.stroke() } }
        }
        g.restore()
        if (plateOnly) return
        // Duese: 1,2 mm Oeffnung fuellt etwa ein Viertel der Breite
        const px = w * 0.2, hole = shown * px, land = hole / 2 + w * 0.035, high = Math.max(7, shown * 0.5 * px)
        const nx = w * 0.3 + (w * 0.4) * t, ny = y0 - high
        g.fillStyle = filament; g.beginPath(); g.roundedRect(w * 0.06, ny, Math.max(1, nx + hole / 2 - w * 0.06), high, Math.min(high / 2, 14), Math.min(high / 2, 14)); g.fill()
        const top = Math.min(ny - 40, h * 0.3), wide = Math.max(w * 0.17, land + 24)
        g.fillStyle = metal; g.beginPath()
        g.moveTo(nx - land, ny); g.lineTo(nx + land, ny); g.lineTo(nx + wide, top); g.lineTo(nx + wide, top - h * 0.12); g.lineTo(nx - wide, top - h * 0.12); g.lineTo(nx - wide, top); g.closePath(); g.fill()
        g.fillStyle = Qt.darker(metal, 1.3); g.fillRect(nx - wide * 0.62, top - h * 0.2, wide * 1.24, h * 0.08)
        g.fillStyle = Theme.ink; g.beginPath(); g.roundedRect(nx - wide * 1.15, -20, wide * 2.3, top - h * 0.2 + 20, 12, 12); g.fill()
        // Kanal: oben 1,75 mm Filament, unten die Oeffnung
        const feed = Math.min(wide * 0.45, 1.75 * px / 2)
        g.fillStyle = filament; g.beginPath()
        g.moveTo(nx - feed, -20); g.lineTo(nx + feed, -20); g.lineTo(nx + feed, top - h * 0.02); g.lineTo(nx + hole / 2, ny - Math.min(16, h * 0.04)); g.lineTo(nx + hole / 2, ny + 1); g.lineTo(nx - hole / 2, ny + 1); g.lineTo(nx - hole / 2, ny - Math.min(16, h * 0.04)); g.lineTo(nx - feed, top - h * 0.02); g.closePath(); g.fill()
    }
}
