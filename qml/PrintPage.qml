import QtQuick
import QtQuick.Dialogs
import Lamina

Item {
    id: page
    readonly property bool ready: App.sliced && !App.stale && !App.slicing
    readonly property bool mini: App.printer.link === "prusalink"
    property bool celebrating: false
    readonly property var live: App.live
    readonly property bool watching: !!live.state && live.state !== "connecting"
    readonly property bool busy: live.state === "printing" || live.state === "paused"
    readonly property var states: ({ idle: "Wartet", printing: "Druckt", paused: "Pausiert", done: "Fertig!", error: "Braucht dich", busy: "Beschäftigt" })
    function enter() { title.play(); host.text = App.savedHost(); celebrating = false }
    Component.onCompleted: host.text = App.savedHost()

    FileDialog {
        id: save
        title: "G-Code speichern"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "gcode"
        nameFilters: ["G-Code (*.gcode)"]
        onAccepted: App.exportTo(selectedFile)
    }
    Connections { target: App; function onSent(started) { if (started) { page.celebrating = true; App.watchPrinter(host.text, secret.text); if (!App.calm) burst.restart() } } }
    Connections { target: App; function onPrinterChanged() { host.text = App.savedHost(); secret.text = "" } }

    Column {
        x: 64; y: 18; width: page.width * 0.42; spacing: 12
        LayerText { id: title; text: page.watching ? page.states[page.live.state] : page.celebrating ? "Läuft!" : page.ready ? "Bereit" : "Fast bereit"; color: "white"; size: 96; slices: 12 }
        Label {
            width: Math.min(parent.width, 470); color: "white"; font.pixelSize: 19
            text: page.watching ? (page.busy && page.live.remaining >= 0 ? "Noch ungefähr " + Theme.duration(page.live.remaining) + "." : page.live.state === "error" ? "Schau auf das Display des Druckers." : page.live.state === "done" ? "Lass die Platte abkühlen, dann löst sich das Teil von selbst." : "Verbunden mit deinem " + App.printer.short + ".")
                : page.celebrating ? "Schau dir die erste Schicht an. Haftet sie sauber, kannst du den Rest dem Drucker überlassen."
                : page.ready ? App.stats.title + " braucht " + Theme.duration(App.stats.seconds) + " und " + Theme.de(App.stats.grams, 1) + " g Material."
                : App.sliced ? "Du hast seit dem letzten Slicen etwas geändert." : "Vor dem Drucken muss das Modell in Schichten zerlegt werden."
        }
        Pill { visible: !page.ready && !page.watching; big: true; fill: "#FFC83D"; text: "Zur Vorschau"; onClicked: page.Window.window.go("vorschau") }
    }
    PrinterFigure {
        id: figure
        anchors { left: parent.left; leftMargin: 80; bottom: parent.bottom; bottomMargin: 30 }
        width: Math.min(page.height * 0.56, page.height - 312, page.width * 0.32)
        kinematics: App.printer.kinematics
        filament: App.slotList[0].color
        line: App.printer.kinematics === "corexy" ? Theme.ink : "white"
        running: page.enabled && (page.watching ? page.live.state === "printing" : App.sending || page.celebrating)
        progress: page.watching ? (page.live.state === "done" ? 1 : Math.max(0.1, page.live.progress)) : App.sending ? App.sendProgress : page.celebrating ? 1 : 0.15
    }
    // Konfetti aus Filamentschnipseln
    Item {
        id: shreds
        property real t: 1
        visible: t < 1
        x: figure.x + figure.width / 2; y: figure.y + figure.height * 0.3
        NumberAnimation { id: burst; target: shreds; property: "t"; from: 0; to: 1; duration: 1700; easing.type: Easing.OutQuad }
        Repeater {
            model: 34
            Rectangle {
                required property int index
                readonly property real a: index * 2.4
                readonly property real v: 190 + (index * 67) % 260
                x: Math.cos(a) * v * shreds.t
                y: Math.sin(a) * v * shreds.t - 160 * shreds.t + 520 * shreds.t * shreds.t
                width: 22; height: 6; radius: 3; rotation: a * 60 + shreds.t * 500
                opacity: 1 - shreds.t
                color: index % 3 ? App.slotList[index % App.slotList.length].color : "#FFC83D"
            }
        }
    }

    // Live-Anzeige
    Card {
        visible: page.watching
        anchors { right: parent.right; rightMargin: 64; top: parent.top; topMargin: 34 }
        width: Math.min(460, page.width * 0.38); pad: 30
        Column {
            width: parent.width; spacing: 18
            Row {
                Ticker { size: 104; text: Math.round((page.live.progress ?? 0) * 100) }
                Text { text: "%"; color: Theme.ink; font { family: Theme.display; pixelSize: 44; weight: 700 } }
            }
            Rectangle {
                width: parent.width; height: 16; radius: 8; color: Theme.wash
                Rectangle { height: 16; radius: 8; width: Math.max(16, parent.width * (page.live.progress ?? 0)); color: App.slotList[0].color; border { width: 1; color: Theme.ink } Behavior on width { enabled: !App.calm; SpringAnimation { spring: 2; damping: 0.3 } } }
            }
            Label { visible: !!page.live.file; width: parent.width; elide: Text.ElideMiddle; wrapMode: Text.NoWrap; text: page.live.file ?? "" }
            Row {
                spacing: 40
                Repeater {
                    model: [["Düse", page.live.nozzle ?? 0, page.live.nozzleTarget ?? 0], ["Bett", page.live.bed ?? 0, page.live.bedTarget ?? 0]]
                    Column {
                        required property var modelData
                        Ticker { size: 34; color: modelData[1] > 45 ? "#C2410C" : Theme.ink; text: Math.round(modelData[1]) + " °C" }
                        Label { color: Theme.soft; text: modelData[0] + (modelData[2] > 0 ? ", Ziel " + Math.round(modelData[2]) + " °C" : ", aus") }
                    }
                }
            }
            Row {
                visible: page.busy; spacing: 10
                Pill { text: page.live.state === "paused" ? "Fortsetzen" : "Pause"; onClicked: App.printerCommand(page.live.state === "paused" ? "resume" : "pause") }
                Pill { id: abort; property bool sure: false; fill: sure ? Theme.bad : Theme.wash; ink: sure ? "white" : Theme.bad; text: sure ? "Wirklich abbrechen?" : "Abbrechen"; onClicked: { if (sure) App.printerCommand("stop"); sure = !sure; relax.restart() } Timer { id: relax; interval: 4000; onTriggered: abort.sure = false } }
            }
            Pill { fill: Theme.wash; text: "Anzeige schließen"; onClicked: App.unwatchPrinter() }
        }
    }
    Card {
        visible: !page.watching
        anchors { right: parent.right; rightMargin: 64; top: parent.top; topMargin: 34 }
        width: Math.min(460, page.width * 0.38); pad: 30
        Column {
            width: parent.width; spacing: 16
            Text { text: "Über das Netzwerk"; color: Theme.ink; font { family: Theme.display; pixelSize: 27; weight: 700; letterSpacing: -0.4 } }
            Label { width: parent.width; color: Theme.soft; text: page.mini ? "Der MINI+ nimmt Dateien über PrusaLink an. Adresse und Passwort zeigt er unter Einstellungen, Netzwerk, PrusaLink." : "Der Kobra S1 braucht dafür die freie Zusatz-Firmware Rinkhals. Ohne sie speicherst du die Datei auf einen USB-Stick." }
            Field { id: host; width: parent.width; placeholderText: "Adresse, zum Beispiel 192.168.1.40" }
            Field { id: secret; visible: page.mini; width: parent.width; placeholderText: "PrusaLink-Passwort (wird nicht gespeichert)"; echoMode: TextInput.Password }
            Row {
                spacing: 10
                Pill { fill: Theme.good; text: App.sending ? Math.round(App.sendProgress * 100) + " %" : "Senden und drucken"; enabled: page.ready && host.text.trim() !== "" && !App.sending; onClicked: App.sendToPrinter(host.text, secret.text, true) }
                Pill { fill: Theme.wash; text: "Verbindung testen"; enabled: host.text.trim() !== "" && !App.sending; onClicked: App.testPrinter(host.text, secret.text) }
            }
            Pill { fill: Theme.wash; text: page.live.state === "connecting" ? "Verbinde" : "Drucker live ansehen"; enabled: host.text.trim() !== "" && page.live.state !== "connecting"; onClicked: App.watchPrinter(host.text, secret.text) }
            Label { width: parent.width; strong: true; text: "Vorher prüfen: Die Platte ist leer und sauber." }
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Text { text: "Auf einen USB-Stick"; color: Theme.ink; font { family: Theme.display; pixelSize: 27; weight: 700; letterSpacing: -0.4 } }
            Pill { text: "G-Code speichern"; enabled: page.ready; onClicked: { save.selectedFile = App.suggestedName(); save.open() } }
        }
    }
}
