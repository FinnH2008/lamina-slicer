import QtQuick
import QtQuick3D
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    readonly property var cur: App.scene.current
    readonly property bool has: App.scene.selected >= 0
    function enter() { if (!App.calm) { view.yaw = -70; view.yaw = -28 } title.play() }

    OrbitView {
        id: view
        anchors.fill: parent
        lineColor: "#9FB4FF"
        lift: Math.min(90, Math.max(14, page.has ? page.cur.h / 2 : 14))
        Behavior on lift { NumberAnimation { duration: Theme.ms(400) } }
        bedContent: Repeater3D {
            id: things
            model: App.scene
            Node {
                id: thing
                required property int index
                required property var model
                property real drop: 0
                property real squash: 1
                readonly property bool chosen: App.scene.selected === index
                position: Qt.vector3d(0, 0, thing.drop)
                scale: Qt.vector3d(1, 1, thing.squash)
                function land() { if (!App.calm) landing.restart() }
                Component.onCompleted: land()
                SequentialAnimation {
                    id: landing
                    PropertyAction { target: thing; property: "drop"; value: 170 }
                    PauseAnimation { duration: 260 + thing.index % 6 * 70 }
                    NumberAnimation { target: thing; property: "drop"; to: 0; duration: 420; easing.type: Easing.InQuad }
                    NumberAnimation { target: thing; property: "squash"; to: 0.82; duration: 70 }
                    NumberAnimation { target: thing; property: "squash"; to: 1; duration: 620; easing.type: Easing.OutElastic }
                }
                Model {
                    objectName: "thing" + thing.index
                    geometry: thing.model.geometry
                    position: thing.model.pos
                    rotation: thing.model.rot
                    scale: Qt.vector3d(thing.model.factor, thing.model.factor, thing.model.factor)
                    pickable: true
                    property int row: thing.index
                    Behavior on rotation { enabled: !App.calm; QuaternionAnimation { duration: 320; easing.type: Easing.OutBack } }
                    materials: PrincipledMaterial {
                        baseColor: thing.model.fits ? App.slotList[Math.min(thing.model.slot, App.slotList.length - 1)].color : "#FF2E2E"
                        roughness: 0.6
                        emissiveFactor: thing.chosen ? Qt.vector3d(0.03, 0.03, 0.03) : Qt.vector3d(0, 0, 0)
                    }
                }
                // Schattenriss auf der Platte zeigt Auswahl und Grundflaeche
                Model {
                    visible: thing.chosen
                    source: "#Cube"
                    position: Qt.vector3d(App.scene.current.x ?? 0, App.scene.current.y ?? 0, -0.05 - thing.drop)
                    scale: Qt.vector3d((thing.model.size.x + 6) / 100, (thing.model.size.y + 6) / 100, 0.001)
                    materials: PrincipledMaterial { baseColor: "#FFC83D"; opacity: 0.85; lighting: PrincipledMaterial.NoLighting }
                }
            }
        }
        // Modelle verschieben, Klick ins Leere hebt die Auswahl auf
        MouseArea {
            id: mouse
            anchors.fill: parent
            property int row: -1
            property point grab
            property bool moved: false
            preventStealing: row >= 0
            onPressed: e => {
                const hit = view.pick(e.x, e.y)
                row = hit.objectHit && hit.objectHit.row !== undefined ? hit.objectHit.row : -1
                moved = false
                if (row < 0) { App.scene.selected = -1; e.accepted = false; return }
                App.scene.selected = row
                const p = view.onBed(e.x, e.y)
                grab = Qt.point(App.scene.current.x - p.x, App.scene.current.y - p.y)
            }
            onPositionChanged: e => {
                if (row < 0) return
                if (!moved) { App.scene.checkpoint(); moved = true }
                const p = view.onBed(e.x, e.y)
                App.scene.move(row, p.x + grab.x, p.y + grab.y)
            }
            onReleased: row = -1
        }
    }

    Column {
        x: 48; y: 18; spacing: 8
        LayerText { id: title; text: App.scene.count ? "Auf der Platte" : "Noch leer"; color: "white"; size: 58 }
        Label { color: "white"; width: 330; text: App.scene.count ? "Modell ziehen zum Verschieben. Neben dem Modell ziehen dreht die Ansicht, das Mausrad zoomt." : "Zieh ein Modell ins Fenster oder hol eins von der Festplatte." }
    }

    Row {
        anchors { left: parent.left; leftMargin: 48; bottom: parent.bottom; bottomMargin: 34 }
        spacing: 10
        Pill { fill: "white"; text: "Hinzufügen"; onClicked: page.Window.window.pick() }
        Pill { fill: "white"; outline: true; text: "Anordnen"; enabled: App.scene.count > 0; onClicked: { App.scene.arrange(); for (let i = 0; i < things.count; ++i) things.objectAt(i).land() } }
        Pill { fill: "white"; outline: true; text: "Rückgängig"; enabled: App.scene.canUndo; onClicked: App.scene.undo() }
    }
    Pill {
        anchors { right: parent.right; rightMargin: 48; bottom: parent.bottom; bottomMargin: 28 }
        big: true; fill: "#FFC83D"; text: "Weiter zum Material"
        enabled: App.scene.count > 0
        onClicked: page.Window.window.go("material")
    }

    Card {
        id: panel
        width: 300; pad: 22
        anchors { right: parent.right; rightMargin: page.has ? 48 : -340; top: parent.top; topMargin: 18 }
        Behavior on anchors.rightMargin { enabled: !App.calm; SpringAnimation { spring: 3.2; damping: 0.32 } }
        Column {
            width: parent.width; spacing: 14
            Text { width: parent.width; text: page.cur.name ?? ""; elide: Text.ElideMiddle; color: Theme.ink; font { family: Theme.display; pixelSize: 23; weight: 700 } }
            Label { text: page.has ? Theme.de(page.cur.w, 1) + " × " + Theme.de(page.cur.d, 1) + " × " + Theme.de(page.cur.h, 1) + " mm" : "" }
            Label { visible: page.has && !page.cur.fits; width: parent.width; color: Theme.bad; strong: true; text: "Zu groß für den " + App.printer.short + "." }
            Item {
                width: parent.width; height: 30
                Label { strong: true; text: "Größe"; anchors.verticalCenter: parent.verticalCenter }
                Label { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: page.has ? Math.round(page.cur.scale * 100) + " %" : "" }
            }
            Track {
                width: parent.width; from: -1; to: 1
                // Logarithmisch: Mitte ist Originalgroesse, Enden sind 25 % und 400 %.
                value: page.has ? Math.log(page.cur.scale) / Math.log(4) : 0
                onPressedChanged: if (pressed) App.scene.checkpoint()
                onMoved: { const s = Math.pow(4, value); App.scene.setScale(App.scene.selected, Math.abs(s - 1) < 0.03 ? 1 : Math.round(s * 100) / 100) }
                Accessible.name: "Größe"
            }
            Label { strong: true; text: "Um 45° drehen" }
            Row {
                spacing: 8
                Repeater {
                    model: ["X", "Y", "Z"]
                    Pill { required property string modelData; required property int index; width: 80; fill: Theme.wash; text: modelData; onClicked: App.scene.rotate(App.scene.selected, index, 45); Accessible.name: "Um " + modelData + " drehen" }
                }
            }
            Pill { width: parent.width; fill: Theme.wash; text: "Flach hinlegen"; onClicked: App.scene.layFlat(App.scene.selected) }
            Label { visible: App.slotList.length > 1; strong: true; text: "Farbe" }
            Row {
                visible: App.slotList.length > 1; spacing: 10
                Repeater {
                    model: App.slotList
                    T.Button {
                        id: dot
                        required property var modelData
                        required property int index
                        width: 40; height: 40
                        Accessible.name: "Spule " + (index + 1)
                        onClicked: { App.scene.checkpoint(); App.scene.setSlot(App.scene.selected, index) }
                        background: Rectangle {
                            radius: 20; color: dot.modelData.color
                            border { width: page.cur.slot === dot.index ? 4 : 1; color: Theme.ink }
                            scale: page.cur.slot === dot.index ? 1.08 : 1
                            Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
                        }
                    }
                }
            }
            Row {
                spacing: 8
                Pill { width: 124; fill: Theme.wash; text: "Verdoppeln"; onClicked: App.scene.duplicate(App.scene.selected) }
                Pill { width: 124; fill: Theme.wash; ink: Theme.bad; text: "Entfernen"; onClicked: App.scene.remove(App.scene.selected) }
            }
        }
    }
}
