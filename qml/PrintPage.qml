import QtQuick
import QtQuick.Dialogs
import Lamina

Item {
    id: page
    readonly property bool ready: App.sliced && !App.stale && !App.slicing
    readonly property bool mini: App.printer.link === "prusalink"
    property bool celebrating: false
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
    Connections { target: App; function onSent(started) { if (started) { page.celebrating = true; if (!App.calm) burst.restart() } } }
    Connections { target: App; function onPrinterChanged() { host.text = App.savedHost(); secret.text = "" } }

    Column {
        x: 64; y: 18; width: page.width * 0.42; spacing: 12
        LayerText { id: title; text: page.celebrating ? "Läuft!" : page.ready ? "Bereit" : "Fast bereit"; color: "white"; size: 96; slices: 12 }
        Label {
            width: Math.min(parent.width, 470); color: "white"; font.pixelSize: 19
            text: page.celebrating ? "Schau dir die erste Schicht an. Haftet sie sauber, kannst du den Rest dem Drucker überlassen."
                : page.ready ? App.stats.title + " braucht " + Theme.duration(App.stats.seconds) + " und " + Theme.de(App.stats.grams, 1) + " g Material."
                : App.sliced ? "Du hast seit dem letzten Slicen etwas geändert." : "Vor dem Drucken muss das Modell in Schichten zerlegt werden."
        }
        Pill { visible: !page.ready; big: true; fill: "#FFC83D"; text: "Zur Vorschau"; onClicked: page.Window.window.go("vorschau") }
    }
    PrinterFigure {
        id: figure
        anchors { left: parent.left; leftMargin: 80; bottom: parent.bottom; bottomMargin: 30 }
        width: Math.min(page.height * 0.56, page.width * 0.32)
        kinematics: App.printer.kinematics
        filament: App.slotList[0].color
        line: App.printer.kinematics === "corexy" ? Theme.ink : "white"
        running: page.enabled && (App.sending || page.celebrating)
        progress: App.sending ? App.sendProgress : page.celebrating ? 1 : 0.15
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

    Card {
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
            Label { width: parent.width; strong: true; text: "Vorher prüfen: Die Platte ist leer und sauber." }
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Text { text: "Auf einen USB-Stick"; color: Theme.ink; font { family: Theme.display; pixelSize: 27; weight: 700; letterSpacing: -0.4 } }
            Pill { text: "G-Code speichern"; enabled: page.ready; onClicked: { save.selectedFile = App.suggestedName(); save.open() } }
        }
    }
}
