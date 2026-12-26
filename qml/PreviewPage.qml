import QtQuick
import QtQuick3D
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    property real progress: 1
    property int mode: 0
    property bool playing: false
    property string failure: ""
    property string details: ""
    readonly property int layers: App.stats.layers ?? 1
    readonly property int shownLayer: App.sliced ? App.layerAt(progress) + (progress >= 0 ? 1 : 0) : 0
    property bool solo: false
    readonly property var cost: { App.spools; App.slotList; App.stats; return App.printCost() }
    readonly property var roles: App.stats.roles ?? []
    readonly property vector3d tip: App.sliced ? App.nozzleAt(progress) : Qt.vector3d(0, 0, 0)

    function enter() { if (App.stale && !App.slicing && App.scene.count) App.slice(); else if (App.sliced && !App.slicing) reveal() }
    function reveal() { if (App.calm) { progress = 1; return } playing = false; grow.restart() }
    Component.onCompleted: enter()
    Connections { target: App; function onSliceFailed(message, details) { page.failure = message; page.details = details }
        function onSliceDone() { page.failure = ""; if (page.mode === 3 && !(App.stats.heat ?? []).length) page.mode = 0; if (page.enabled) page.reveal() } }

    NumberAnimation { id: grow; target: page; property: "progress"; from: 0; to: 1; duration: 2600; easing.type: Easing.InOutCubic }
    NumberAnimation {
        id: play; target: page; property: "progress"; from: page.progress; to: 1
        duration: Math.max(500, 40000 * (1 - page.progress))
        onFinished: page.playing = false
    }
    function toggle() {
        grow.stop()
        if (playing) { play.stop(); playing = false; return }
        if (progress >= 0.999) progress = 0
        playing = true
        play.start()
    }

    OrbitView {
        id: view
        anchors.fill: parent
        plateColor: "#2C223C"
        lineColor: "#6E5E8A"
        visible: App.sliced && !App.slicing
        lift: App.sliced ? Math.min(100, App.nozzleAt(1).z / 2) : 20
        distance: Math.max(170, Math.max(bedW, bedH) * 1.45)
        bedContent: [
            Model {
                geometry: App.toolpath
                castsShadows: false
                materials: CustomMaterial {
                    shadingMode: CustomMaterial.Shaded
                    cullMode: Material.NoCulling
                    vertexShader: "toolpath.vert"
                    fragmentShader: "toolpath.frag"
                    property real progress: page.progress
                    property real mode: page.mode
                    property real start: page.solo && page.shownLayer > 1 ? App.progressAtLayer(page.shownLayer - 2) : -1
                    property real glow: App.calm ? 0 : (page.progress < 1 ? 1 : 0)
                    property color cOuter: "#FF8A3D"
                    property color cInner: "#FFD34E"
                    property color cSparse: "#D6455D"
                    property color cSolid: "#8E6BFF"
                    property color cTop: "#FF6FAE"
                    property color cBottom: "#4C9BFF"
                    property color cBridge: "#37D6E0"
                    property color cSupport: "#56C271"
                    property color cTower: "#B8B3C7"
                    property color cIroned: "#F7F3E8"
                    property color cSlow: "#3D6BFF"
                    property color cMid: "#49D6A2"
                    property color cFast: "#FF5A36"
                    property color slot0: App.slotList[0].color
                    property color slot1: App.slotList.length > 1 ? App.slotList[1].color : slot0
                    property color slot2: App.slotList.length > 2 ? App.slotList[2].color : slot0
                    property color slot3: App.slotList.length > 3 ? App.slotList[3].color : slot0
                }
            },
            Node {
                visible: page.progress < 0.9995 && App.sliced
                position: page.tip
                Model { source: "#Cone"; z: 2.6; eulerRotation.x: -90; scale: Qt.vector3d(0.07, 0.05, 0.07); materials: PrincipledMaterial { baseColor: "#E9E4F5"; roughness: 0.4 } }
                Model { source: "#Cylinder"; z: 10; eulerRotation.x: 90; scale: Qt.vector3d(0.1, 0.1, 0.1); materials: PrincipledMaterial { baseColor: "#E9E4F5"; roughness: 0.4 } }
            }
        ]
    }

    // Waehrend die Engine rechnet: ein Block wird in Scheiben zerlegt.
    Item {
        id: busy
        anchors.fill: parent
        visible: App.slicing
        property real beat: 0
        NumberAnimation on beat { running: busy.visible && !App.calm; from: 0; to: 1; duration: 1500; loops: Animation.Infinite }
        Repeater {
            model: 11
            Rectangle {
                required property int index
                readonly property real wave: Math.sin((busy.beat - index / 11) * 2 * Math.PI)
                width: 300 + 50 * Math.sin(index * 0.7); height: 20; radius: 10
                x: parent.width / 2 - width / 2 + wave * 70
                y: parent.height * 0.62 - index * 26
                color: App.slotList[index % App.slotList.length].color
                opacity: 0.75 + 0.25 * wave
            }
        }
        LayerText { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: parent.height * 0.62 + 50 } text: "Wird in Schichten zerlegt"; color: "white"; size: 34 }
        Pill { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 34 } fill: "white"; outline: true; text: "Abbrechen"; onClicked: { App.cancelSlice(); page.Window.window.go("rezept") } }
    }

    Column {
        visible: !App.sliced && !App.slicing
        anchors.centerIn: parent; spacing: 18
        LayerText { text: page.failure ? "Das ging schief" : "Noch nichts zu sehen"; color: "white"; size: 54 }
        Label { color: "white"; font.pixelSize: 18; text: page.failure ? page.failure : App.scene.count ? "Ein Klick, dann zerlegt Lamina dein Modell in Schichten." : "Leg zuerst ein Modell auf die Platte." }
        Label { visible: App.expert && page.details !== ""; width: 620; color: "#D9D2E6"; font.pixelSize: 14; text: page.details; maximumLineCount: 10; elide: Text.ElideRight }
        Pill { big: true; fill: "#FFC83D"; text: App.scene.count ? page.failure ? "Noch einmal versuchen" : "Slicen" : "Zur Platte"; onClicked: App.scene.count ? App.slice() : page.Window.window.go("platte") }
    }

    // Kennzahlen
    Column {
        visible: view.visible
        x: 48; y: 14; width: 330; spacing: 4
        Ticker { text: Theme.duration(App.stats.seconds ?? 0); color: "white"; size: 62 }
        Label { color: "#D9D2E6"; font.pixelSize: 18; text: App.sliced ? Theme.de(App.stats.grams, App.stats.grams < 20 ? 1 : 0) + " g, " + Theme.de(App.stats.meters, 1) + " m Filament, " + page.layers + " Schichten" : "" }
        Label { color: "#D9D2E6"; text: App.stats.title ?? "" }
        Label { visible: page.cost.cost >= 0; color: "#4BE3A8"; font.pixelSize: 18; text: visible ? "Material für " + Theme.de(page.cost.cost, 2) + " €" : "" }
        Label { visible: page.cost.low !== ""; width: 330; color: "#FFC83D"; text: page.cost.low }
        Item { width: 1; height: 8 }
        Rectangle {
            visible: App.sliced && App.stats.changes > 20 && App.stats.changeMeasured
            width: parent.width; height: tip1.height + 28; radius: 14; color: "#3A2D50"
            Label { id: tip1; x: 16; y: 14; width: parent.width - 32; color: "white"; text: App.stats.changes + " Farbwechsel kosten rund " + Theme.duration(App.stats.changeSeconds ?? 0) + ". Schneller wird es, wenn weniger Schichten mehrere Farben haben." }
        }
        Repeater {
            model: App.stats.warnings ?? []
            Label { required property string modelData; width: 330; color: "#FFC83D"; text: modelData }
        }
    }

    Column {
        visible: view.visible && page.mode !== 3 && App.pauses.length > 0
        anchors { right: parent.right; rightMargin: 170; top: parent.top; topMargin: 24 }
        spacing: 8
        Repeater {
            model: App.pauses
            Rectangle {
                id: stopCard
                required property var modelData
                required property int index
                width: 236; height: 46; radius: 23; color: "#3A2D50"
                transform: Rise { Component.onCompleted: play() }
                Label { x: 18; anchors.verticalCenter: parent.verticalCenter; color: "white"; text: (stopCard.modelData.color ? "Farbwechsel" : "Pause") + " vor Schicht " + stopCard.modelData.layer }
                Pill { anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } width: 30; height: 30; fill: "#5B4C75"; text: "×"; Accessible.name: "Pause entfernen"; onClicked: App.removePause(stopCard.index) }
            }
        }
    }

    // Farbmodus und Legende
    Column {
        visible: view.visible
        anchors { left: parent.left; leftMargin: 48; bottom: parent.bottom; bottomMargin: 30 }
        spacing: 12
        // Womit der Drucker seine Zeit verbringt
        Column {
            visible: page.mode === 1; spacing: 5
            Repeater {
                model: [["Außenwand", "#FF8A3D"], ["Innenwand", "#FFD34E"], ["Füllung", "#D6455D"], ["Volle Lage", "#8E6BFF"], ["Decke", "#FF6FAE"], ["Boden", "#4C9BFF"], ["Brücke", "#37D6E0"], ["Stütze", "#56C271"], ["Turm", "#B8B3C7"], ["Geglättet", "#F7F3E8"]]
                Item {
                    id: role
                    required property var modelData
                    required property int index
                    readonly property real share: page.roles[index] ?? 0
                    visible: share > 0.002; width: 340; height: 20
                    Label { color: "white"; text: role.modelData[0] }
                    Rectangle { x: 100; y: 5; height: 10; radius: 5; color: role.modelData[1]; width: page.mode === 1 ? 10 + role.share * 170 : 0; Behavior on width { enabled: !App.calm; SpringAnimation { spring: 2.6; damping: 0.24 } } }
                    Label { anchors.right: parent.right; color: "white"; text: role.share < 0.01 ? "unter 1 %" : Math.round(role.share * 100) + " %" }
                }
            }
        }
        Label {
            visible: page.mode === 3; width: 330; color: "white"
            text: "Die Farbe zeigt, wie warm eine Schicht noch ist, wenn die nächste kommt. " + (App.stats.heatHigh - App.stats.heatLow > 1.5 ? "Die Düse regelt beim Drucken zwischen " + Math.round(App.stats.heatLow) + " und " + Math.round(App.stats.heatHigh) + " °C." : "Die Düse bleibt bei " + Math.round(App.stats.heatHigh ?? 0) + " °C.") + (App.stats.cooling > 20 ? " Fürs Kühlen kommen " + Theme.duration(Math.max(60, App.stats.cooling)) + " dazu." : "")
        }
        Row {
            visible: page.mode === 3; spacing: 10
            Label { color: "white"; text: "25" }
            Rectangle { y: 5; width: 200; height: 10; radius: 5; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#294DBF" } GradientStop { position: 0.5; color: "#FAB840" } GradientStop { position: 1; color: "#FF291A" } } }
            Label { color: "white"; text: Math.round((App.stats.firm ?? 60) + 10) + " °C" }
        }
        Row {
            visible: page.mode === 2; spacing: 10
            Label { color: "white"; text: "0" }
            Rectangle { y: 5; width: 200; height: 10; radius: 5; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "#3D6BFF" } GradientStop { position: 0.5; color: "#49D6A2" } GradientStop { position: 1; color: "#FF5A36" } } }
            Label { color: "white"; text: Math.round(App.stats.maxFeed ?? 0) + " mm/s" }
        }
        Row {
            spacing: 8
            Repeater {
                model: (App.stats.heat ?? []).length ? ["Material", "Bauteil", "Tempo", "Wärme"] : ["Material", "Bauteil", "Tempo"]
                Pill { required property string modelData; required property int index; fill: "white"; outline: page.mode !== index; text: modelData; onClicked: page.mode = index }
            }
        }
        Toggle { tone: "white"; textColor: "white"; text: "Nur diese Schicht"; checked: page.solo; onToggled: page.solo = checked }
    }

    HeatCurves {
        visible: view.visible && page.mode === 3 && rows.length > 0
        anchors { right: parent.right; rightMargin: 176; top: parent.top; topMargin: 24; bottom: parent.bottom; bottomMargin: 110 }
        rows: App.stats.heat ?? []
        firm: App.stats.firm ?? 60
        at: page.shownLayer
    }
    // Schichtregler: so hoch wie das Werkstueck gedacht
    Item {
        visible: view.visible
        anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 24; bottom: parent.bottom; bottomMargin: 110 }
        width: 90
        T.Slider {
            id: slider
            orientation: Qt.Vertical
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
            width: 44
            from: 1; to: page.layers; stepSize: 1
            value: page.shownLayer
            Accessible.name: "Schicht"
            onMoved: { grow.stop(); play.stop(); page.playing = false; page.progress = App.progressAtLayer(Math.round(value) - 1) }
            background: Item {
                Repeater {
                    model: App.pauses
                    Rectangle { required property var modelData; x: -26; width: 60; height: 4; radius: 2; y: (1 - (modelData.layer - 1) / Math.max(1, page.layers - 1)) * (slider.height - 24) + 10; color: "#FFC83D" }
                }
                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: 4; height: parent.height; radius: 2; color: "#5B4C75" }
                Rectangle { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom } width: 10; radius: 5; height: (1 - slider.visualPosition) * parent.height; color: App.slotList[0].color; border { width: 1; color: "#B9AED0" } }
            }
            handle: Rectangle {
                x: 0; y: slider.visualPosition * (slider.height - height)
                width: 44; height: slider.pressed ? 18 : 24; radius: 12; color: "white"
                border { width: slider.visualFocus ? 3 : 0; color: "#FFC83D" }
                Behavior on height { enabled: !App.calm; SpringAnimation { spring: 6; damping: 0.25 } }
                Text { anchors { right: parent.left; rightMargin: 12; verticalCenter: parent.verticalCenter } text: page.shownLayer; color: "white"; font { family: Theme.display; pixelSize: 26; weight: 700 } }
            }
        }
    }
    Row {
        visible: view.visible
        anchors { right: parent.right; rightMargin: 48; bottom: parent.bottom; bottomMargin: 28 }
        spacing: 12
        Pill { big: true; fill: "white"; outline: true; visible: !App.trial && !App.stale && page.shownLayer > 1 && page.shownLayer < page.layers; text: "Hier pausieren"; Accessible.description: "Vor dieser Schicht anhalten, zum Beispiel für eine Mutter"; onClicked: App.addPause(page.shownLayer, false) }
        Pill { big: true; fill: "white"; outline: true; visible: App.printer.slots === 1 && !App.trial && !App.stale && page.shownLayer > 1 && page.shownLayer < page.layers; text: "Hier Farbe wechseln"; onClicked: App.addPause(page.shownLayer, true) }
        Pill { big: true; fill: "white"; outline: true; text: page.playing ? "Anhalten" : "Abspielen"; onClicked: page.toggle() }
        Pill { big: true; fill: "white"; outline: true; visible: App.trial && App.scene.count > 0; text: "Zurück zu meinem Modell"; onClicked: App.slice() }
        Pill { big: true; fill: "#FFC83D"; visible: App.stale; text: "Neu slicen"; onClicked: App.slice() }
        Pill { big: true; fill: "#FFC83D"; visible: !App.stale; text: "Weiter zum Drucken"; onClicked: page.Window.window.go("drucken") }
    }
}
