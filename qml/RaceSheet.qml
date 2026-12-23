import QtQuick
import Lamina

// Rezept-Rennen: vier Rezepte werden wirklich geslict und treten gegeneinander an.
Rectangle {
    id: root
    property bool open: false
    property real run: 0
    readonly property bool ready: App.race.length > 0 && App.race.every(r => r.state !== "running")
    readonly property real slowest: Math.max(1, ...App.race.map(r => r.seconds ?? 0))
    readonly property real fastest: Math.min(1e12, ...App.race.map(r => r.seconds ?? 1e12))
    readonly property real heaviest: Math.max(0.1, ...App.race.map(r => r.grams ?? 0))
    function start() {
        const ids = ["schnell", "alltag", "schaustueck", "funktion"]
        const mine = App.recipe.own ? "alltag" : App.recipe.id
        if (!ids.includes(mine)) ids[1] = mine
        run = 0; open = true; App.startRace(ids)
    }
    function close() { App.stopRace(); open = false }
    Connections { target: App; function onRaceFinished() { if (App.calm) root.run = 1; else dash.restart() } }
    NumberAnimation { id: dash; target: root; property: "run"; from: 0; to: 1; duration: 4200; easing.type: Easing.InOutSine }
    visible: y < parent.height
    y: open ? 0 : parent.height + 10
    width: parent.width; height: parent.height
    color: Theme.ink
    Behavior on y { enabled: !App.calm; NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
    MouseArea { anchors.fill: parent }

    Column {
        x: 64; y: 30; spacing: 8
        LayerText { text: root.ready ? root.run >= 1 ? "Im Ziel" : "Los!" : "Auf die Plätze"; color: "white"; size: 62 }
        Label { color: "white"; font.pixelSize: 18; text: root.ready ? "Wer zuerst ankommt, druckt am schnellsten. Je dicker der Strang, desto mehr Material." : "Lamina slict dein Modell gerade viermal, mit jedem Rezept einmal." }
    }
    Column {
        id: lanes
        anchors { left: parent.left; right: parent.right; margins: 64; top: parent.top; topMargin: 180 }
        spacing: 10
        Repeater {
            model: App.race
            Item {
                id: lane
                required property var modelData
                required property int index
                readonly property bool done: modelData.state === "done"
                readonly property real p: done ? Math.min(1, root.run * root.slowest / modelData.seconds) : 0
                readonly property bool winner: done && modelData.seconds === root.fastest && p >= 1
                readonly property color tone: ["#FFC83D", "#FF7153", "#4BE3A8", "#7FA2FF"][index]
                readonly property real track: width - 330
                width: lanes.width; height: Math.min(112, (root.height - 300) / 4)
                Label { y: -2; color: "white"; strong: true; font.pixelSize: 18; text: lane.modelData.name }
                Rectangle { y: parent.height * 0.58; width: lane.track; height: 2; color: "#454A57" }
                Rectangle { anchors.verticalCenter: axis.verticalCenter; width: Math.max(0, lane.p * lane.track); height: 8 + 22 * (lane.modelData.grams ?? 0) / root.heaviest; radius: height / 2; color: lane.tone }
                Rectangle { x: lane.track; y: parent.height * 0.58 - 22; width: 4; height: 44; radius: 2; color: "white" }
                Item { id: axis; y: parent.height * 0.58; height: 2 }
                Item { // Duese
                    x: lane.p * lane.track + (idle.running ? idle.wiggle : 0); y: axis.y - 14
                    Rectangle { x: -11; y: -24; width: 22; height: 18; radius: 5; color: "white" }
                    Rectangle { x: -6; y: -7; width: 12; height: 7; color: "white" }
                    Rectangle { x: -2.5; y: 0; width: 5; height: 6; color: lane.tone }
                    SequentialAnimation { id: idle; property real wiggle: 0; running: root.open && lane.modelData.state === "running" && !App.calm; loops: Animation.Infinite
                        NumberAnimation { target: idle; property: "wiggle"; to: 9; duration: 90 + lane.index * 23 } NumberAnimation { target: idle; property: "wiggle"; to: 0; duration: 110 + lane.index * 17 } }
                }
                Label { visible: lane.modelData.state === "failed"; anchors.verticalCenter: axis.verticalCenter; x: 40; color: "#FF9D8F"; text: "Mit diesem Rezept lässt sich das Modell nicht slicen." }
                Row {
                    anchors { right: parent.right; verticalCenter: axis.verticalCenter }
                    width: 300; spacing: 14; opacity: lane.p >= 1 ? 1 : 0; enabled: opacity > 0
                    scale: opacity > 0 ? 1 : 0.7
                    Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.18 } }
                    Column {
                        width: 170
                        Text { text: Theme.duration(lane.modelData.seconds ?? 0); color: lane.winner ? lane.tone : "white"; font { family: Theme.display; pixelSize: 27; weight: 750 } }
                        Label { color: "#C9CDD6"; text: Theme.de(lane.modelData.grams ?? 0, 1) + " g" }
                    }
                    Pill { anchors.verticalCenter: parent.verticalCenter; fill: lane.tone; text: "Nehmen"; onClicked: { App.setRecipe(lane.modelData.id); root.close() } }
                }
            }
        }
    }
    Pill { anchors { left: parent.left; leftMargin: 64; bottom: parent.bottom; bottomMargin: 28 } big: true; fill: "white"; outline: true; text: root.ready ? "Schließen" : "Abbrechen"; onClicked: root.close() }
    Pill { anchors { right: parent.right; rightMargin: 64; bottom: parent.bottom; bottomMargin: 28 } visible: root.run >= 1; big: true; fill: "white"; outline: true; text: "Noch mal ansehen"; onClicked: dash.restart() }
}
