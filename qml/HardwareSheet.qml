import QtQuick
import Lamina

// Ausstattung: was am Drucker angeschraubt ist. Alles andere in Lamina richtet sich danach.
Rectangle {
    id: root
    property bool open: false
    readonly property var hw: App.hardware
    readonly property var mat: App.slotList[0]
    signal go(string page)
    function show() { open = true; title.play(); up.play() }
    function close() { open = false }
    visible: y < parent.height
    y: open ? 0 : parent.height + 10
    width: parent.width; height: parent.height
    color: "#CDBDF5"
    Behavior on y { enabled: !App.calm; NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: e => e.accepted = true }
    focus: open
    Keys.onEscapePressed: close()

    LayerText { id: title; x: 64; y: 22; size: 56; text: "Ausstattung" }
    Row {
        anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 30 }
        spacing: 10
        Pill { outline: true; text: "Drucker wechseln"; onClicked: { root.close(); root.go("start") } }
        Pill { text: "Fertig"; onClicked: root.close() }
    }

    Item {
        id: left
        x: 64; y: 116; width: root.width * 0.36; height: root.height - 140
        NozzleArt { width: parent.width; height: parent.height - facts.height - 22; lively: root.open }
        Column {
            id: facts
            anchors.bottom: parent.bottom; width: parent.width; spacing: 4
            Label { width: parent.width; strong: true; font.pixelSize: 18; text: "Bahnen " + Theme.de(root.hw.width, 2) + " mm breit, Schichten " + Theme.de(root.hw.thin, 2) + " bis " + Theme.de(root.hw.thick, 2) + " mm" }
            Label { width: parent.width; text: root.mat.name + ": höchstens " + (root.mat.values.maxFlow < 1 ? Theme.de(root.mat.values.maxFlow, 2) : Theme.de(root.mat.values.maxFlow, 1)) + " mm³/s, Düse " + Math.round(root.mat.values.nozzle) + " °C, Bett " + Math.round(root.mat.values.bed) + " °C" }
        }
    }
    Flickable {
        anchors { left: left.right; leftMargin: 48; right: parent.right; rightMargin: 48; top: left.top; bottom: parent.bottom }
        contentHeight: sheet.height + 24; clip: true; boundsBehavior: Flickable.StopAtBounds
        Column {
            id: sheet
            width: parent.width; spacing: 14
            transform: Rise { id: up; order: 2 }
            HardwarePicker { width: parent.width; topPadding: 4; tight: root.height < 700 }
            Repeater { // Was die Auswahl fuer das eingelegte Material heisst
                model: [root.hw.nozzle < 0.25 ? "So feine Düsen brauchen sauberes, ungefülltes Filament und sehr viel Zeit. Am " + App.printer.short + " ist das ein Versuch, der Hersteller bietet sie nicht an." : root.hw.nozzle > 0.8 ? "Das ist größer als alles, was der Hersteller für den " + App.printer.short + " anbietet. Die Werte sind hochgerechnet, fang mit einem kleinen Teil an." : "",
                        root.mat.blocked ? root.mat.brand + " " + root.mat.name + ": " + root.mat.blocked : "",
                        root.mat.level === "care" && root.mat.notes.length ? root.mat.brand + " " + root.mat.name + ": " + root.mat.notes[0] : "",
                        App.printer.id === "prusa-mini" ? "Stell den Durchmesser auch im Menü des MINI+ ein, sonst fragt er vor jedem Druck nach." : ""].filter(s => s !== "")
                Row {
                    required property string modelData
                    width: sheet.width; spacing: 10
                    Rectangle { y: 6; width: 10; height: 10; radius: 5; color: Theme.bad }
                    Label { width: parent.width - 20; text: modelData }
                }
            }
        }
    }
}
