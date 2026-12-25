import QtQuick
import Lamina

// Was ist neu: erscheint nach einem Update von selbst und zeigt die Neuerung, statt sie nur zu nennen.
Rectangle {
    id: root
    property bool open: false
    property int tile: 0
    function show() { open = true; title.play(); tile = 0; for (const c of [one, two, three]) c.play(); App.newsSeen() }
    function close() { open = false }
    signal go(string page)
    visible: y < parent.height
    y: open ? 0 : parent.height + 10
    width: parent.width; height: parent.height
    color: "#FFC83D"
    Behavior on y { enabled: !App.calm; NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: e => e.accepted = true }
    focus: open
    Keys.onEscapePressed: close()

    LayerText { id: title; x: 64; y: 22; size: 56; text: "Neu in " + App.version }
    Pill { anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 30 } outline: true; text: "Schließen"; onClicked: root.close() }

    component Tile: Card {
        id: tile
        property int order: 0
        property string name
        property string what
        default property alias body: art.data
        function play() { up.play() }
        transform: Rise { id: up; order: tile.order * 2; from: 140 }
        pad: 26; height: root.height - 186
        Column {
            anchors.fill: parent; spacing: 14
            Item { id: art; width: parent.width; height: tile.height - words.height - 52 - 28 }
            Column {
                id: words
                width: parent.width; spacing: 8
                Text { width: parent.width; wrapMode: Text.WordWrap; text: tile.name; color: Theme.ink; font { family: Theme.display; pixelSize: 28; weight: 700; letterSpacing: -0.4 } }
                Label { width: parent.width; text: tile.what }
            }
        }
    }

    Row {
        x: 64; y: 116; spacing: 22
        Tile {
            id: one
            order: 0; width: (root.width - 128 - 44) * 0.46
            name: "Schrägen ohne Stufen"
            what: "Erst druckt der Drucker die Stufen. Dann fährt die Düse schräg darüber hinauf und legt auf dem Rückweg eine glatte Haut auf die Fläche. Das geht bis etwa 30 Grad und ist noch ein Versuch: Probier es zuerst mit einem kleinen Teil."
            SlopeArt { anchors.fill: parent; mode: 2; lively: root.open }
        }
        Tile {
            id: two
            order: 1; width: (root.width - 128 - 44) * 0.27
            name: "Die Düse folgt der Form"
            what: "Bei den meisten Rezepten schon eingeschaltet: Flache Schrägen werden ruhiger und kosten kaum mehr Zeit."
            SlopeArt { anchors.fill: parent; mode: 1; lively: root.open }
        }
        Tile {
            id: three
            order: 2; width: (root.width - 128 - 44) * 0.27
            name: "Dünn, wo es zählt"
            what: "An steileren Rundungen druckt Lamina auf Wunsch feinere Schichten, dazwischen normal hohe."
            Canvas {
                id: vary
                property real t: App.calm ? 1 : 0
                anchors.fill: parent
                onTChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                NumberAnimation on t { running: root.open && !App.calm; from: 0; to: 1; duration: 2600; easing.type: Easing.OutCubic }
                onPaint: {
                    const g = getContext("2d"); g.reset()
                    const c = App.slotList[0].color, H = height * 0.92, r = Math.min(width * 0.46, H * 0.62)
                    let z = 0, i = 0
                    while (z < H * t && z < H) {
                        const high = z / H, k = Math.max(0, (z - (H - r)) / r)         // oben Kuppel, unten gerade Wand
                        const h = 15 - 11 * Math.min(1, k * 1.7), half = z < H - r ? r : r * Math.sqrt(Math.max(0.0, 1 - k * k))
                        if (half < 3) break
                        g.fillStyle = i++ % 2 ? Qt.darker(c, 1.22) : c
                        g.beginPath(); g.roundedRect(width / 2 - half, height - z - h + 0.6, half * 2, h - 0.8, h / 2, h / 2); g.fill()
                        z += h
                    }
                }
            }
        }
    }
    Row {
        anchors { right: parent.right; rightMargin: 64; bottom: parent.bottom; bottomMargin: 18 }
        spacing: 12
        Label { anchors.verticalCenter: parent.verticalCenter; text: "Alles drei findest du beim Rezept unter „Schrägen“." }
        Pill { text: "Zum Rezept"; onClicked: { root.close(); root.go("rezept") } }
    }
}
