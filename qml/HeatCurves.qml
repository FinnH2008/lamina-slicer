import QtQuick

// Was der Rechenkern fuer jede Schicht ausgerechnet hat. Die Hoehe entspricht dem Schichtregler daneben.
Item {
    id: root
    property var rows: []
    property real firm: 60
    property int at: 1
    readonly property var now: rows[Math.max(0, Math.min(rows.length - 1, at - 1))] ?? [0, 0, 0, 0, 0]
    readonly property var tracks: [["Düse", " °C", "#FF7153"], ["Luft", " %", "#7FD6F2"], ["Schicht", " °C", "#FFC83D"]]
    property real grown: 1
    width: 246
    onVisibleChanged: if (visible && !App.calm) grow.restart()
    onRowsChanged: plot.requestPaint()
    onGrownChanged: plot.requestPaint()
    NumberAnimation { id: grow; target: root; property: "grown"; from: 0; to: 1; duration: 1100; easing.type: Easing.OutCubic }

    Row {
        spacing: 9
        Repeater {
            model: root.tracks
            Column {
                required property var modelData
                required property int index
                width: 76; spacing: 0
                Label { color: "#D9D2E6"; font.pixelSize: 14; text: modelData[0] }
                Text { text: Math.round(root.now[index]) + modelData[1]; color: modelData[2]; font { family: Theme.display; pixelSize: 22; weight: 700 } }
            }
        }
    }
    Canvas {
        id: plot
        anchors { fill: parent; topMargin: 58 }
        onHeightChanged: requestPaint()
        Accessible.role: Accessible.Graphic
        Accessible.name: "Verlauf von Düse, Lüfter und Schichttemperatur über die Höhe"
        onPaint: {
            const g = getContext("2d"); g.reset()
            const n = root.rows.length, h = height, w = 76
            if (n < 2) return
            let lo = 1e9, hi = -1e9
            for (const r of root.rows) { lo = Math.min(lo, r[0]); hi = Math.max(hi, r[0]) }
            const range = [[Math.min(lo, hi - 12) - 2, hi + 2], [0, 100], [25, root.firm + 12]]
            const step = Math.max(1, Math.floor(n / 400)), shown = Math.max(2, Math.floor(n * root.grown))
            for (let k = 0; k < 3; ++k) {
                const x0 = k * (w + 9), a = range[k][0], b = range[k][1], px = v => x0 + 3 + Math.max(0, Math.min(1, (v - a) / (b - a))) * (w - 6)
                g.fillStyle = "#33274A"; g.beginPath(); g.roundedRect(x0, 0, w, h, 10, 10); g.fill()
                if (k === 2) { g.strokeStyle = "#8D7FA8"; g.lineWidth = 1.5; g.setLineDash([4, 4]); g.beginPath(); g.moveTo(px(root.firm), 6); g.lineTo(px(root.firm), h - 6); g.stroke(); g.setLineDash([]) }
                g.save(); g.beginPath(); g.roundedRect(x0, 0, w, h, 10, 10); g.clip()
                g.beginPath(); g.moveTo(x0, h)
                for (let i = 0; i < shown; i += step) g.lineTo(px(root.rows[i][k]), h - i / (n - 1) * h)
                g.lineTo(x0, h - (shown - 1) / (n - 1) * h); g.closePath()
                g.fillStyle = root.tracks[k][2]; g.globalAlpha = 0.28; g.fill(); g.globalAlpha = 1
                g.beginPath()
                for (let i = 0; i < shown; i += step) { const x = px(root.rows[i][k]), y = h - i / (n - 1) * h; if (i) g.lineTo(x, y); else g.moveTo(x, y) }
                g.strokeStyle = root.tracks[k][2]; g.lineWidth = 2.6; g.lineJoin = "round"; g.stroke(); g.restore()
            }
        }
    }
    Rectangle { // aktuelle Schicht
        width: 246; height: 2; color: "white"
        y: 58 + (1 - (root.at - 1) / Math.max(1, root.rows.length - 1)) * (plot.height - 2)
    }
}
