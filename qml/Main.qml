import QtQuick
import QtQuick.Dialogs
import Lamina

Window {
    id: win
    width: 1360; height: 860
    minimumWidth: 1120; minimumHeight: 720
    visible: true
    title: "Lamina"

    property string page: App.welcomed ? "start" : "willkommen"
    property string mood: page === "willkommen" ? "start" : page // Farbe und Muster
    property color base: Theme.pages.start.color
    readonly property var world: Theme.pages[mood]
    readonly property var steps: ["platte", "material", "rezept", "vorschau", "drucken"]

    function go(p: string): void {
        if (p === page) return
        guideSheet.open = newsSheet.open = hardwareSheet.open = false
        page = p
        setMood(p === "willkommen" ? "start" : p)
    }
    function setMood(m: string): void {
        const next = Theme.pages[m].color, from = wipe.active ? wipe.color : base
        mood = m
        if (Qt.colorEqual(next, from)) return
        base = from
        wipe.color = next
        if (App.calm) base = next
        else wipe.start()
    }
    function advise(): void { if (App.scene.count) guideSheet.show() }
    function equip(): void { hardwareSheet.show() }
    function news(): void { newsSheet.show() }
    function pick(): void { fileDialog.open() }
    function keep(): void { if (App.scene.count) saveDialog.open() }

    color: base

    FileDialog {
        id: fileDialog
        title: "Modell öffnen"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Modelle und Projekte (*.stl *.3mf *.obj *.lamina)"]
        onAccepted: App.open(selectedFiles)
    }
    FileDialog {
        id: saveDialog
        title: "Projekt speichern"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "lamina"
        nameFilters: ["Lamina-Projekt (*.lamina)"]
        onAccepted: App.saveProject(selectedFile)
    }
    Shortcut { sequences: [StandardKey.Save]; onActivated: win.keep() }
    Shortcut { sequence: "Ctrl+D"; enabled: win.page === "platte"; onActivated: App.scene.duplicate(App.scene.selected) }
    Shortcut { sequences: [StandardKey.Open]; onActivated: win.pick() }
    Shortcut { sequences: [StandardKey.Undo]; onActivated: App.scene.undo() }
    Shortcut { sequences: [StandardKey.Delete]; enabled: win.page === "platte"; onActivated: App.scene.remove(App.scene.selected) }
    Repeater {
        model: win.steps
        Item {
            required property string modelData
            required property int index
            Shortcut { sequence: "Ctrl+" + (index + 1); onActivated: win.go(modelData) }
        }
    }

    // Seitenwechsel: Die neue Farbe wird Bahn fuer Bahn aufgedruckt.
    Item {
        id: wipe
        property color color
        property real t: 0
        property bool active: false
        readonly property int lanes: 10
        anchors.fill: parent
        visible: active
        function start() { t = 0; active = true; run.restart() }
        NumberAnimation {
            id: run
            target: wipe; property: "t"; from: 0; to: 1; duration: 620; easing.type: Easing.InOutSine
            onFinished: { win.base = wipe.color; wipe.active = false }
        }
        Repeater {
            model: wipe.lanes
            Item {
                id: lane
                required property int index
                readonly property int k: wipe.lanes - 1 - index
                readonly property real p: Math.max(0, Math.min(1, wipe.t * 2.2 - k / wipe.lanes * 1.2))
                readonly property bool fromLeft: k % 2 === 0
                y: Math.floor(index * wipe.height / wipe.lanes)
                width: wipe.width
                height: Math.ceil(wipe.height / wipe.lanes) + 1
                Rectangle {
                    color: wipe.color
                    height: parent.height
                    width: lane.p * (parent.width + height)
                    x: lane.fromLeft ? -height / 2 : parent.width + height / 2 - width
                    radius: lane.p < 1 ? height / 2 : 0
                }
            }
        }
    }

    Backdrop { id: backdrop; anchors.fill: parent; page: win.mood }
    HoverHandler { onPointChanged: { backdrop.px = point.position.x; backdrop.py = point.position.y } }

    // Seiten bleiben erhalten, nachdem sie einmal offen waren.
    Item {
        id: stage
        anchors { fill: parent; topMargin: 88 }
        Repeater {
            model: [["willkommen", "WelcomePage"], ["start", "StartPage"], ["platte", "PlatePage"], ["material", "MaterialPage"], ["rezept", "RecipePage"],
                    ["vorschau", "PreviewPage"], ["drucken", "PrintPage"], ["feinschliff", "TunePage"],
                    ["doktor", "DoctorPage"], ["werkstatt", "WorkshopPage"]]
            Loader {
                id: holder
                required property var modelData
                readonly property bool here: win.page === modelData[0]
                anchors.fill: parent
                active: false
                enabled: here
                visible: opacity > 0
                opacity: 0
                source: "qrc:/qt/qml/Lamina/" + modelData[1] + ".qml"
                states: State { name: "here"; when: holder.here; PropertyChanges { holder.opacity: 1 } }
                transitions: [
                    Transition { to: "here"; SequentialAnimation {
                        PauseAnimation { duration: Theme.ms(400) }
                        ScriptAction { script: if (holder.item && holder.item.enter) holder.item.enter() }
                        NumberAnimation { property: "opacity"; duration: Theme.ms(220) }
                    } },
                    Transition { from: "here"; NumberAnimation { property: "opacity"; duration: Theme.ms(140) } }
                ]
                onHereChanged: if (here) active = true
                Component.onCompleted: if (here) active = true
            }
        }
    }

    GuideSheet { id: guideSheet; parent: stage }
    HardwareSheet { id: hardwareSheet; parent: stage; onGo: p => win.go(p) }
    NewsSheet { id: newsSheet; parent: stage; onGo: p => win.go(p) }
    Timer { interval: 900; running: App.newsWaiting; onTriggered: newsSheet.show() }

    StrandNav {
        id: nav
        visible: win.page !== "willkommen"
        width: parent.width; height: 88
        page: win.page
        steps: win.steps
        tone: win.world.on
        onPicked: p => win.go(p)
        onEquip: win.equip()
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onDropped: e => { if (e.hasUrls) { App.open(e.urls); e.accept() } }
        Rectangle {
            anchors { fill: parent; margins: 14 }
            visible: drop.containsDrag
            radius: 26
            color: "#CC17191F"
            LayerText { anchors.centerIn: parent; text: "Loslassen, dann landet es"; color: "white"; size: 54 }
        }
    }

    Connections {
        target: App
        function onToast(text, good) { toast.show(text, good) }
        function onSliceFailed(message, details) { if (details) console.warn(details); toast.show(message, false); if (win.page === "vorschau" && !App.sliced) win.go("platte") }
    }
    Connections {
        target: App.scene
        function onLanded() { App.welcomed = true; if (win.page === "start" || win.page === "willkommen") win.go("platte") }
    }

    Rectangle {
        id: toast
        property bool good: true
        property bool up: false
        function show(text, ok) { message.text = text; good = ok; up = true; hide.restart() }
        anchors.horizontalCenter: parent.horizontalCenter
        y: up ? parent.height - height - 26 : parent.height + 20
        width: Math.min(parent.width - 80, message.implicitWidth + 68); height: message.height + 28
        radius: 16
        color: Theme.ink
        border { width: 1; color: "#3A3E48" }
        Behavior on y { enabled: !App.calm; SpringAnimation { spring: 3.4; damping: 0.28 } }
        Rectangle { x: 18; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; radius: 7; color: toast.good ? "#4BE3A8" : "#FF7153" }
        Label { id: message; x: 46; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, win.width - 160); color: "white"; Accessible.role: Accessible.AlertMessage; Accessible.name: text }
        Timer { id: hide; interval: 4600; onTriggered: toast.up = false }
        TapHandler { onTapped: toast.up = false }
    }
}
