import QtQuick
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    function enter() { title.play(); doodle.play() }

    Column {
        id: hero
        x: 64
        anchors { verticalCenter: parent.verticalCenter; verticalCenterOffset: -24 }
        width: Math.min(620, parent.width * 0.48)
        spacing: 20
        LayerText { id: title; text: "Was drucken\nwir heute?"; size: Math.min(104, page.width * 0.076); slices: 14 }
        Doodle { id: doodle; width: Math.min(title.implicitWidth, hero.width); height: 34 }
        Label { width: 470; font.pixelSize: 19; text: "Zieh eine STL-, 3MF- oder OBJ-Datei ins Fenster. Lamina legt sie auf die Platte und bringt für über 200 Filamente fertige Profile mit." }
        Row {
            spacing: 14
            Pill { big: true; text: "Modell öffnen"; onClicked: page.Window.window.pick() }
            Pill { big: true; outline: true; text: "Beispiel laden"; onClicked: App.openSample() }
        }
        Column {
            visible: App.recent.length > 0
            spacing: 8
            Label { strong: true; text: "Zuletzt geöffnet" }
            Flow {
                width: hero.width; spacing: 8
                Repeater {
                    model: App.recent
                    Pill {
                        required property string modelData
                        text: modelData.split(/[\\/]/).pop()
                        outline: true
                        onClicked: App.open([modelData.startsWith("/") ? "file://" + modelData : "file:///" + modelData])
                    }
                }
            }
        }
        Label {
            visible: !App.engineReady
            width: hero.width; color: Theme.bad; strong: true
            text: "Die Slicing-Engine fehlt. Installiere OrcaSlicer oder lege es in den Ordner „engine“ neben Lamina."
        }
    }

    Pill {
        readonly property var hw: App.hardware
        anchors { horizontalCenter: figures.horizontalCenter; top: figures.bottom; topMargin: 30 }
        height: 36; outline: true
        text: "Düse " + Theme.de(hw.nozzle, hw.nozzle === 0.25 ? 2 : 1) + " mm, " + hw.plates.find(k => k.id === hw.plate).name
        Accessible.description: "Düse und Druckplatte ändern"
        onClicked: page.Window.window.equip()
    }
    Row {
        id: figures
        anchors { right: parent.right; rightMargin: 64; verticalCenter: parent.verticalCenter; verticalCenterOffset: -16 }
        spacing: 22
        Repeater {
            model: App.printers
            T.Button {
                id: card
                required property var modelData
                readonly property bool chosen: App.printer.id === modelData.id
                width: Math.min(270, page.width * 0.2); height: width * 1.42
                Accessible.name: modelData.name
                Accessible.checked: chosen
                onClicked: App.setPrinter(modelData.id)
                y: chosen ? -14 : 14
                Behavior on y { enabled: !App.calm; SpringAnimation { spring: 3.5; damping: 0.22 } }
                background: Rectangle {
                    radius: 28
                    color: card.chosen ? Theme.ink : "transparent"
                    border { width: 3; color: Theme.ink }
                    Behavior on color { ColorAnimation { duration: Theme.ms(250) } }
                    Rectangle { anchors { fill: parent; margins: -6 } radius: 33; color: "transparent"; border { width: 2; color: Theme.ink } visible: card.visualFocus }
                }
                contentItem: Item {
                    PrinterFigure {
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 26 }
                        width: card.width * 0.68
                        kinematics: card.modelData.kinematics
                        line: card.chosen && kinematics !== "corexy" ? "#F4F6F8" : Theme.ink
                        filament: card.chosen ? App.slotList[0].color : "#FF7153"
                        running: card.chosen || card.hovered
                    }
                    Column {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 24 }
                        spacing: 4
                        Text { width: parent.width; text: card.modelData.name; wrapMode: Text.WordWrap; lineHeight: 0.95; color: card.chosen ? "white" : Theme.ink; font { family: Theme.display; pixelSize: 25; weight: 700; letterSpacing: -0.5 } }
                        Label { width: parent.width; color: card.chosen ? "white" : Theme.ink; text: card.modelData.bed[0] + " × " + card.modelData.bed[1] + " × " + card.modelData.height + " mm" }
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }

    Row {
        anchors { left: parent.left; leftMargin: 64; bottom: parent.bottom; bottomMargin: 30 }
        spacing: 26
        Toggle { text: "Ohne Animationen"; checked: App.calm; onToggled: App.calm = checked }
        Pill { height: 32; outline: true; text: "Einrichtung"; Accessible.description: "Einrichtung wiederholen"; onClicked: page.Window.window.go("willkommen") }
        Toggle { visible: App.canUpdate; text: "Automatische Updates"; checked: App.autoUpdate; onToggled: App.autoUpdate = checked }
    }
    Row {
        anchors { right: parent.right; rightMargin: 64; bottom: parent.bottom; bottomMargin: 24 }
        spacing: 16
        Pill { height: 32; anchors.verticalCenter: parent.verticalCenter; outline: true; text: "Was ist neu?"; onClicked: page.Window.window.news() }
        Label { anchors.verticalCenter: parent.verticalCenter; text: App.updateReady ? "Lamina " + App.updateReady + " ist bereit" : "Version " + App.version }
        Pill { visible: App.updateReady !== ""; text: "Jetzt neu starten"; onClicked: App.restartForUpdate() }
    }
}
