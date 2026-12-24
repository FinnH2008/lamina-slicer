import QtQuick
import QtQuick3D
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    readonly property var cur: App.scene.current
    readonly property bool has: App.scene.selected >= 0
    readonly property var report: App.scene.report
    property bool hangs: false
    readonly property bool cutting: has && tabs.at === 3
    readonly property real cutZ: has ? cutter.value * cur.h : 0
    function num(t) { return parseFloat(String(t).replace(",", ".")) }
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
                property real grown: 1
                readonly property bool chosen: App.scene.selected === index
                readonly property real h: thing.model.size.z
                position: Qt.vector3d(0, 0, thing.drop)
                scale: Qt.vector3d(1, 1, thing.squash)
                function land() { if (!App.calm) { landing.stop(); growing.restart() } }
                function hop() { if (!App.calm) landing.restart() }
                Component.onCompleted: land()
                // Neue Teile werden auf die Platte gedruckt ...
                SequentialAnimation {
                    id: growing
                    PropertyAction { target: thing; property: "grown"; value: 0 }
                    PauseAnimation { duration: 260 + Math.max(0, thing.index) % 6 * 90 }
                    NumberAnimation { target: thing; property: "grown"; to: 0.999; duration: 1300; easing.type: Easing.InOutSine }
                    PropertyAction { target: thing; property: "grown"; value: 1 }
                    NumberAnimation { target: thing; property: "squash"; to: 0.93; duration: 70 }
                    NumberAnimation { target: thing; property: "squash"; to: 1; duration: 560; easing.type: Easing.OutElastic }
                }
                // ... und huepfen beim Anordnen.
                SequentialAnimation {
                    id: landing
                    PauseAnimation { duration: Math.max(0, thing.index) % 8 * 55 }
                    NumberAnimation { target: thing; property: "drop"; to: 34; duration: 190; easing.type: Easing.OutQuad }
                    NumberAnimation { target: thing; property: "drop"; to: 0; duration: 210; easing.type: Easing.InQuad }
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
                    materials: CustomMaterial {
                        shadingMode: CustomMaterial.Shaded
                        cullMode: Material.NoCulling
                        vertexShader: "thing.vert"
                        fragmentShader: "thing.frag"
                        property real top: thing.grown < 1 ? thing.grown * thing.h : 9999
                        property color tint: thing.model.fits ? App.slotList[Math.min(thing.model.slot, App.slotList.length - 1)].color : "#FF2E2E"
                        property color zoneTint: thing.model.zone.slot >= 0 ? App.slotList[Math.min(thing.model.zone.slot, App.slotList.length - 1)].color : Qt.lighter(tint, 1.35)
                        property real zoneLow: thing.model.zone.to > 0 ? thing.model.zone.from : 0
                        property real zoneHigh: thing.model.zone.to > 0 ? thing.model.zone.to : -1
                        property real overhang: page.hangs ? 1 : 0
                        property real cut: thing.chosen && page.cutting ? page.cutZ : 0
                        property real chosen: thing.chosen ? 1 : 0
                    }
                }
                Node {
                    visible: thing.grown < 1
                    position: Qt.vector3d(thing.model.center.x + Math.sin(thing.grown * 46) * thing.model.size.x * 0.4, thing.model.center.y + Math.cos(thing.grown * 31) * thing.model.size.y * 0.4, thing.grown * thing.h)
                    Model { source: "#Cone"; z: 4; eulerRotation.x: -90; scale: Qt.vector3d(0.1, 0.08, 0.1); materials: PrincipledMaterial { baseColor: "white"; roughness: 0.4 } }
                    Model { source: "#Cylinder"; z: 14; eulerRotation.x: 90; scale: Qt.vector3d(0.14, 0.12, 0.14); materials: PrincipledMaterial { baseColor: "white"; roughness: 0.4 } }
                }
                Model {
                    visible: thing.chosen && page.cutting
                    source: "#Cube"
                    position: Qt.vector3d(thing.model.center.x, thing.model.center.y, page.cutZ)
                    scale: Qt.vector3d((thing.model.size.x + 24) / 100, (thing.model.size.y + 24) / 100, 0.002)
                    materials: PrincipledMaterial { baseColor: "#FFC83D"; opacity: 0.4; lighting: PrincipledMaterial.NoLighting }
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
        Pill { fill: "white"; text: "Datei"; onClicked: page.Window.window.pick() }
        Pill { fill: tray.open ? "#FFC83D" : "white"; text: "Formen"; onClicked: tray.open = !tray.open }
        Pill { fill: "white"; outline: true; text: "Anordnen"; enabled: App.scene.count > 0; onClicked: { App.scene.arrange(); for (let i = 0; i < things.count; ++i) things.objectAt(i).hop() } }
        Pill { fill: "white"; outline: true; text: "Rückgängig"; enabled: App.scene.canUndo; onClicked: App.scene.undo() }
        Pill { fill: "white"; outline: true; text: "Speichern"; enabled: App.scene.count > 0; onClicked: page.Window.window.keep() }
    }
    Pill {
        anchors { right: next.left; rightMargin: 12; bottom: parent.bottom; bottomMargin: 28 }
        big: true; fill: "#C9F2D9"; text: "Perfekt einstellen"
        visible: App.scene.count > 0
        onClicked: page.Window.window.advise()
        Accessible.description: "Lamina schaut sich das Teil an und schlägt Druckwerte vor"
    }
    Pill {
        id: next
        anchors { right: parent.right; rightMargin: 48; bottom: parent.bottom; bottomMargin: 28 }
        big: true; fill: "#FFC83D"; text: "Weiter zum Material"
        enabled: App.scene.count > 0
        onClicked: page.Window.window.go("material")
    }

    // Was Lamina am gewaehlten Teil auffaellt
    Column {
        x: 48; y: 180; spacing: 10; width: 330
        visible: page.has && App.scene.report.volume > 0
        component Hint: Rectangle {
            id: hint
            property string text
            property string action
            signal acted()
            width: 330; height: words.height + 24 + (action ? 46 : 0); radius: 16; color: "#D9142A8C"
            transform: Rise { id: hr; Component.onCompleted: play() }
            onVisibleChanged: if (visible) hr.play()
            Label { id: words; x: 16; y: 12; width: parent.width - 32; color: "white"; text: hint.text }
            Pill { x: 14; y: words.height + 20; height: 34; visible: hint.action !== ""; fill: "#FFC83D"; text: hint.action; onClicked: hint.acted() }
        }
        Hint { visible: !!page.report.needsSupport && !App.recipe.supports; text: "Hier hängen etwa " + Theme.de((page.report.overhang ?? 0) / 100, 1) + " cm² frei in der Luft."; action: "Stützen einschalten"; onActed: App.setSupports(true) }
        Hint { visible: !!page.report.wobbly && !App.recipe.brim; text: "Das Teil steht auf wenig Fläche. Ein Rand hält es fest."; action: "Rand einschalten"; onActed: App.setBrim(true) }
        Hint { visible: (page.report.open ?? 0) > 0; text: "Das Modell hat Löcher im Netz. Die Engine flickt sie, schau in der Vorschau genau hin." }
        Toggle { visible: !!page.report.needsSupport; tone: "white"; textColor: "white"; text: "Überhänge rot zeigen"; checked: page.hangs; onToggled: page.hangs = checked }
    }

    // Formen
    Rectangle {
        id: tray
        property bool open: false
        anchors { left: parent.left; leftMargin: 48 }
        y: open ? parent.height - 90 - height : parent.height + 12
        visible: y < parent.height
        width: Math.min(700, page.width - 420); height: 236; radius: 22; color: Theme.paper
        Behavior on y { enabled: !App.calm; SpringAnimation { spring: 3.4; damping: 0.28 } }
        MouseArea { anchors.fill: parent }
        Row {
            x: 18; y: 14; spacing: 4
            Repeater {
                model: [["wuerfel", "Würfel"], ["zylinder", "Zylinder"], ["kugel", "Kugel"], ["kegel", "Kegel"], ["ring", "Ring"], ["haken", "S-Haken"]]
                T.Button {
                    id: shape
                    required property var modelData
                    width: (tray.width - 56) / 6; height: 118
                    Accessible.name: modelData[1] + " hinzufügen"
                    onClicked: App.addShape(modelData[0], page.num(edge.text) || 30)
                    background: Rectangle { radius: 16; color: shape.hovered ? Theme.wash : "transparent"; border { width: shape.visualFocus ? 2 : 0; color: Theme.ink } }
                    scale: shape.down ? 0.92 : 1
                    Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 6; damping: 0.2 } }
                    contentItem: Item {
                        ShapeIcon { anchors.horizontalCenter: parent.horizontalCenter; y: 6; width: 80; height: 80; kind: shape.modelData[0]; lively: shape.hovered }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 90; text: shape.modelData[1] }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
        Row {
            x: 22; y: 138; spacing: 8
            Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: "Größe" }
            Field { id: edge; width: 64; height: 36; text: "30"; Accessible.name: "Größe in Millimeter"; validator: RegularExpressionValidator { regularExpression: /\d{1,3}([.,]\d)?/ } }
            Label { anchors.verticalCenter: parent.verticalCenter; text: "mm" }
        }
        Row {
            x: 22; y: 184; spacing: 10
            Field { id: words2; width: tray.width - 44 - 10 * 3 - loop.width - two.width - make.width; height: 40; placeholderText: "Text für ein Schild"; maximumLength: 24; onAccepted: make.clicked() }
            Toggle { id: loop; anchors.verticalCenter: parent.verticalCenter; text: "Öse"; checked: true }
            Toggle { id: two; anchors.verticalCenter: parent.verticalCenter; visible: App.printer.slots > 1; width: visible ? implicitWidth : 0; text: "Zweifarbig"; checked: true }
            Pill { id: make; text: "Schild"; onClicked: App.addSign(words2.text, 12, loop.checked, two.visible && two.checked) }
        }
    }

    Card {
        id: panel
        readonly property bool tight: page.height < 690
        readonly property int gap: tight ? 7 : 12
        width: 332; pad: 20
        anchors { right: parent.right; rightMargin: page.has ? 48 : -380; top: parent.top; topMargin: 18 }
        Behavior on anchors.rightMargin { enabled: !App.calm; SpringAnimation { spring: 3.2; damping: 0.32 } }
        Behavior on height { enabled: !App.calm; NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        height: implicitHeight
        Column {
            width: parent.width; spacing: panel.gap
            Text { width: parent.width; text: page.cur.name ?? ""; elide: Text.ElideMiddle; color: Theme.ink; font { family: Theme.display; pixelSize: 23; weight: 700 } }
            Label { width: parent.width; text: page.has ? Theme.de(page.cur.w, 1) + " × " + Theme.de(page.cur.d, 1) + " × " + Theme.de(page.cur.h, 1) + " mm" + (page.report.volume ? ", " + Theme.de(page.report.volume / 1000, 1) + " cm³" : "") : "" }
            Label { visible: page.has && !page.cur.fits; width: parent.width; color: Theme.bad; strong: true; text: "Passt so nicht auf den " + App.printer.short + "." }
            Tabs { id: tabs; width: parent.width; names: ["Lage", "Größe", "Teil", "Schnitt"] }

            Column {
                visible: tabs.at === 0; width: parent.width; spacing: panel.gap
                Pill { width: parent.width; text: "Beste Lage finden"; onClicked: App.scene.autoPose(App.scene.selected) }
                Pill { width: parent.width; fill: Theme.wash; text: "Flach hinlegen"; onClicked: App.scene.layFlat(App.scene.selected) }
                Row {
                    spacing: 8
                    Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: "Drehen um" }
                    Field { id: angle; width: 62; height: 34; text: "45"; Accessible.name: "Winkel"; validator: RegularExpressionValidator { regularExpression: /-?\d{1,3}([.,]\d)?/ } }
                    Label { anchors.verticalCenter: parent.verticalCenter; text: "Grad" }
                }
                Row { spacing: 8; Repeater { model: ["X", "Y", "Z"]; Pill { required property string modelData; required property int index; width: 92; fill: Theme.wash; text: modelData; Accessible.name: "Um " + modelData + " drehen"; onClicked: App.scene.rotate(App.scene.selected, index, page.num(angle.text) || 0) } } }
                Label { strong: true; text: "Spiegeln" }
                Row { spacing: 8; Repeater { model: ["X", "Y", "Z"]; Pill { required property string modelData; required property int index; width: 92; fill: Theme.wash; text: modelData; Accessible.name: "Entlang " + modelData + " spiegeln"; onClicked: App.scene.mirror(App.scene.selected, index) } } }
            }
            Column {
                visible: tabs.at === 1; width: parent.width; spacing: panel.gap
                Item {
                    width: parent.width; height: 26
                    Label { strong: true; text: "Maßstab" }
                    Ticker { anchors.right: parent.right; size: 20; text: page.has ? Math.round(page.cur.scale * 100) + " %" : "" }
                }
                Track {
                    width: parent.width; from: -1; to: 1
                    // Logarithmisch: Mitte ist Originalgroesse, Enden sind 25 % und 400 %.
                    value: page.has ? Math.log(page.cur.scale) / Math.log(4) : 0
                    onPressedChanged: if (pressed) App.scene.checkpoint()
                    onMoved: { const s = Math.pow(4, value); App.scene.setScale(App.scene.selected, Math.abs(s - 1) < 0.03 ? 1 : Math.round(s * 100) / 100) }
                    Accessible.name: "Größe"
                }
                Label { width: parent.width; color: Theme.soft; text: "Oder ein Maß eintippen, die anderen ziehen mit." }
                Row {
                    spacing: 8
                    Repeater {
                        model: 3
                        Column {
                            required property int index
                            spacing: 4
                            Label { text: ["Breite", "Tiefe", "Höhe"][index] }
                            Field { width: 92; height: 38; text: page.has ? Theme.de([page.cur.w, page.cur.d, page.cur.h][index], 1) : ""; Accessible.name: ["Breite", "Tiefe", "Höhe"][index] + " in Millimeter"; validator: RegularExpressionValidator { regularExpression: /\d{1,3}([.,]\d{1,2})?/ } onEditingFinished: if (page.has && Math.abs(page.num(text) - [page.cur.w, page.cur.d, page.cur.h][index]) > 0.06) App.scene.setSize(App.scene.selected, index, page.num(text)) }
                        }
                    }
                }
            }
            Column {
                visible: tabs.at === 2; width: parent.width; spacing: panel.gap
                Label { visible: !panel.tight; width: parent.width; color: Theme.soft; text: "Gilt nur für dieses Teil." }
                Item { width: parent.width; height: 34; Label { anchors.verticalCenter: parent.verticalCenter; text: "Wände" }
                    Stepper { anchors.right: parent.right; recipe: parseInt(App.recipe.walls) || 3; value: parseInt(page.cur.walls) || 0; onPicked: v => App.scene.setParam(App.scene.selected, "wall_loops", v ? String(v) : "") } }
                Item { width: parent.width; height: 34; Label { anchors.verticalCenter: parent.verticalCenter; text: "Füllung in %" }
                    Field { anchors.right: parent.right; width: 82; height: 34; placeholderText: "Rezept"; text: page.cur.infill ?? ""; validator: IntValidator { bottom: 0; top: 100 } onTextEdited: if (acceptableInput || text === "") App.scene.setParam(App.scene.selected, "sparse_infill_density", text === "" ? "" : text + "%") } }
                Row {
                    visible: App.slotList.length > 1; spacing: 10
                    Repeater { model: App.slotList; Dot { required property var modelData; required property int index; tint: modelData.color; on: page.cur.slot === index; name: "Spule " + (index + 1); onClicked: { App.scene.checkpoint(); App.scene.setSlot(App.scene.selected, index) } } }
                }
                Rectangle { width: parent.width; height: 1; color: Theme.line }
                Toggle { id: zoneOn; text: "Eigene Höhenzone"; checked: (page.cur.zoneTo ?? 0) > 0; onToggled: App.scene.setZone(App.scene.selected, checked ? Math.round(page.cur.h * 5) / 10 : 0, checked ? Math.round(page.cur.h * 10) / 10 : 0, "", checked && App.slotList.length > 1 ? 1 : -1) }
                Column {
                    id: zone
                    visible: zoneOn.checked; width: parent.width; spacing: 10
                    function put(from, to, fill, slot) { App.scene.setZone(App.scene.selected, from, to, fill, slot) }
                    Row {
                        spacing: 6
                        Label { anchors.verticalCenter: parent.verticalCenter; text: "von" }
                        Field { width: 62; height: 34; leftPadding: 8; rightPadding: 8; text: Theme.de(page.cur.zoneFrom ?? 0, 1); Accessible.name: "Zone von"; onEditingFinished: if (page.num(text) < page.cur.zoneTo) zone.put(page.num(text), page.cur.zoneTo, page.cur.zoneInfill, page.cur.zoneSlot) }
                        Label { anchors.verticalCenter: parent.verticalCenter; text: "bis" }
                        Field { width: 62; height: 34; leftPadding: 8; rightPadding: 8; text: Theme.de(page.cur.zoneTo ?? 0, 1); Accessible.name: "Zone bis"; onEditingFinished: if (page.num(text) > page.cur.zoneFrom) zone.put(page.cur.zoneFrom, page.num(text), page.cur.zoneInfill, page.cur.zoneSlot) }
                        Label { anchors.verticalCenter: parent.verticalCenter; text: "mm" }
                    }
                    Item { width: parent.width; height: 34; Label { anchors.verticalCenter: parent.verticalCenter; text: "Füllung in %" }
                        Field { anchors.right: parent.right; width: 82; height: 34; placeholderText: "gleich"; text: page.cur.zoneInfill ?? ""; validator: IntValidator { bottom: 0; top: 100 } onEditingFinished: zone.put(page.cur.zoneFrom, page.cur.zoneTo, text, page.cur.zoneSlot) } }
                    Row {
                        visible: App.slotList.length > 1; spacing: 10
                        Repeater { model: App.slotList; Dot { required property var modelData; required property int index; tint: modelData.color; on: page.cur.zoneSlot === index; name: "Zone mit Spule " + (index + 1); onClicked: zone.put(page.cur.zoneFrom, page.cur.zoneTo, page.cur.zoneInfill, on ? -1 : index) } }
                    }
                }
            }
            Column {
                visible: tabs.at === 3; width: parent.width; spacing: panel.gap
                Label { width: parent.width; text: "Teilt das Modell waagerecht und schließt beide Schnittflächen. Dreh es vorher, wenn du anders schneiden willst." }
                Item { width: parent.width; height: 26; Label { strong: true; text: "Schnitthöhe" } Ticker { anchors.right: parent.right; size: 20; text: Theme.de(page.cutZ, 1) + " mm" } }
                Track { id: cutter; width: parent.width; from: 0.02; to: 0.98; value: 0.5; Accessible.name: "Schnitthöhe" }
                Pill { width: parent.width; text: "Durchschneiden"; onClicked: { App.scene.cut(App.scene.selected, page.cutZ); tabs.at = 0 } }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Row {
                spacing: 6
                Pill { width: 94; fill: Theme.wash; text: "Kopie"; onClicked: App.scene.duplicate(App.scene.selected) }
                Pill { width: 94; fill: Theme.wash; text: "Füllen"; Accessible.name: "Platte mit Kopien füllen"; onClicked: App.scene.fill(App.scene.selected) }
                Pill { width: 92; fill: Theme.wash; ink: Theme.bad; text: "Entfernen"; onClicked: App.scene.remove(App.scene.selected) }
            }
        }
    }
}
