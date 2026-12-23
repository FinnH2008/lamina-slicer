import QtQuick
import Lamina

// Schnitt durch ein gedrucktes Teil. Waende, Fuellung und Schichthoehe sind echt.
Item {
    id: root
    property color filament: App.slotList[0].color
    readonly property int walls: Math.min(8, parseInt(App.recipe.walls))
    readonly property real infill: parseFloat(App.recipe.infill) / 100
    readonly property real layerH: App.recipe.layer
    property real shownLayer: layerH
    property real shownInfill: infill
    Behavior on shownLayer { NumberAnimation { duration: Theme.ms(350); easing.type: Easing.OutCubic } }
    Behavior on shownInfill { NumberAnimation { duration: Theme.ms(350); easing.type: Easing.OutCubic } }
    onShownLayerChanged: canvas.requestPaint()
    onShownInfillChanged: canvas.requestPaint()
    onWallsChanged: canvas.requestPaint()
    onFilamentChanged: canvas.requestPaint()
    Accessible.role: Accessible.Graphic
    Accessible.name: "Schnittbild: " + walls + " Wände, " + Math.round(infill * 100) + " Prozent Füllung"

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const g = getContext("2d")
            g.reset()
            const px = width / 9.2                       // ein Millimeter
            const h = root.shownLayer * px * 2.2         // ueberhoeht, damit man es sieht
            const lw = 0.45 * px
            const rows = Math.floor(height / h)
            const bead = (x, y, w, c) => { g.fillStyle = c; g.beginPath(); g.roundedRect(x + 0.5, y + 0.5, w - 1, h - 1, h / 2, h / 2); g.fill() }
            const dark = Qt.darker(root.filament, 1.22), light = root.filament
            for (let r = 0; r < rows; ++r) {
                const y = height - (r + 1) * h
                // Leichte Woelbung der Aussenseite, damit Schichthoehe spuerbar wird
                const off = (1 + Math.sin(r * h / height * 5.2)) * px * 0.45
                for (let w = 0; w < root.walls; ++w) {
                    bead(off + w * lw, y, lw, w === 0 ? light : dark)
                    bead(width - off - (w + 1) * lw, y, lw, w === 0 ? light : dark)
                }
                const x0 = off + root.walls * lw, x1 = width - off - root.walls * lw
                if (r < 3 || r >= rows - 3) { bead(x0, y, x1 - x0, dark); continue }
                if (root.shownInfill <= 0.005) continue
                const gap = Math.max(lw, lw / root.shownInfill)
                const phase = (r * h * 0.7) % gap
                for (let x = x0 - gap + phase; x < x1; x += gap)
                    if (x > x0 && x + lw < x1) bead(x, y, lw, Qt.rgba(dark.r, dark.g, dark.b, 0.75))
            }
        }
    }
}
