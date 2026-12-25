import QtQuick
import QtQuick.Dialogs
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    property int slot: 0
    property string family: ""
    readonly property int active: Math.min(slot, App.slotList.length - 1)
    readonly property var mine: App.slotList[active]
    readonly property var origins: ({ stock: "Herstellerprofil", sister: "Vom Schwestermodell", derived: "Abgeleitet", measured: "Von dir gemessen" })
    readonly property var swatches: ["#F6F6F2", "#B9BDC4", "#22252B", "#D7263D", "#FF5A36", "#FF9F1C", "#FFD23F", "#7BC950", "#0F7F5F", "#2EC4D6", "#2456E6", "#6B3FD4", "#F48FB1", "#8A5A3B"]
    readonly property var found: {
        const q = search.text.trim().toLowerCase().split(/\s+/)
        return App.materials.filter(m => (!family || m.family === family)
            && q.every(w => (m.brand + " " + m.name + " " + m.type).toLowerCase().includes(w)))
    }
    property int wave: 0
    function enter() { title.play(); ++wave; for (let i = 0; i < seats.count; ++i) seats.itemAt(i).roll() }

    ColorDialog { id: colorDialog; title: "Filamentfarbe"; onAccepted: App.setSlotColor(page.active, selectedColor) }

    // Links: eingelegte Spulen
    Column {
        id: left
        x: 48; y: 18; width: 400; spacing: 20
        LayerText { id: title; text: "Material"; size: 58 }
        Row {
            spacing: 14
            Repeater {
                id: seats
                model: App.slotList.length
                T.Button {
                    id: seat
                    required property int index
                    readonly property bool here: page.active === index
                    width: App.slotList.length > 3 ? 86 : App.printer.slots > 1 ? 100 : 170; height: width
                    y: here ? 0 : 10
                    Behavior on y { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.2 } }
                    Accessible.name: "Spule " + (index + 1) + ": " + App.slotList[index].brand + " " + App.slotList[index].name
                    onClicked: page.slot = index
                    function roll() { if (!App.calm) rolling.restart() }
                    transform: Translate { id: shift }
                    ParallelAnimation {
                        id: rolling
                        NumberAnimation { target: shift; property: "x"; from: -520; to: 0; duration: 750 + seat.index * 120; easing.type: Easing.OutCubic }
                        NumberAnimation { target: disc; property: "turn"; from: -700; to: 0; duration: 750 + seat.index * 120; easing.type: Easing.OutCubic }
                    }
                    contentItem: Spool { id: disc; width: seat.width; color: App.slotList[seat.index].color; spinning: seat.hovered || seat.here && App.slicing }
                    Rectangle { anchors { horizontalCenter: parent.horizontalCenter; top: parent.bottom; topMargin: 8 } width: seat.here ? 36 : 0; height: 6; radius: 3; color: Theme.ink; Behavior on width { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.25 } } }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
            T.Button {
                id: plus
                visible: App.slotList.length < App.printer.slots
                width: 64; height: 64; y: 18
                Accessible.name: "Spule hinzufügen"
                onClicked: { App.addSlot(); page.slot = App.slotList.length - 1 }
                background: Rectangle { radius: 32; color: plus.hovered ? Theme.ink : "transparent"; border { width: 3; color: Theme.ink } Behavior on color { ColorAnimation { duration: Theme.ms(150) } } }
                contentItem: Text { text: "+"; color: plus.hovered ? "white" : Theme.ink; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font { family: Theme.display; pixelSize: 34 } }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
        Item { width: 1; height: 4 }
        Card {
            width: parent.width
            Column {
                width: parent.width; spacing: 12
                Text { width: parent.width; wrapMode: Text.WordWrap; lineHeight: 0.95; text: page.mine.brand + " " + page.mine.name; color: Theme.ink; font { family: Theme.display; pixelSize: 27; weight: 700; letterSpacing: -0.5 } }
                Label { width: parent.width; color: Theme.soft; text: page.origins[page.mine.origin] + ". " + (page.mine.origin === "measured" ? "Deine Messwerte gehen vor." : page.mine.source + ".") }
                Row {
                    spacing: 24
                    Repeater {
                        model: [[Math.round(page.mine.values.nozzle) + " °C", "Düse"], [Math.round(page.mine.values.bed) + " °C", "Bett"], [Theme.de(page.mine.values.maxFlow, page.mine.values.maxFlow < 4 ? 2 : 0) + " mm³/s", "Durchfluss"]]
                        Column {
                            required property var modelData
                            Text { text: modelData[0]; color: Theme.ink; font { family: Theme.display; pixelSize: 22; weight: 650 } }
                            Label { color: Theme.soft; text: modelData[1] }
                        }
                    }
                }
                Label { visible: App.expert; width: parent.width; text: "Flussfaktor " + Theme.de(page.mine.values.ratio, 3) + ", Pressure Advance " + Theme.de(page.mine.values.pa, 3) + ", Lüfter " + Math.round(page.mine.values.fanMin) + " bis " + Math.round(page.mine.values.fanMax) + " %" }
                Label { visible: !!page.mine.dry; width: parent.width; text: page.mine.dry ? "Trocknen: " + page.mine.dry.temp + " °C, " + page.mine.dry.hours + " Stunden" + (page.mine.dry.sourced ? "" : " (Richtwert)") : "" }
                Repeater {
                    model: page.mine.notes
                    Row {
                        required property string modelData
                        spacing: 10; width: parent.width
                        Rectangle { y: 6; width: 8; height: 8; radius: 4; color: page.mine.level === "no" ? Theme.bad : "#E08A00" }
                        Label { width: parent.width - 18; text: modelData }
                    }
                }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater {
                        model: page.swatches
                        T.Button {
                            id: sw
                            required property string modelData
                            readonly property bool here: Qt.colorEqual(page.mine.color, modelData)
                            width: 32; height: 32
                            Accessible.name: "Farbe " + modelData
                            onClicked: App.setSlotColor(page.active, modelData)
                            background: Rectangle { radius: sw.here ? 9 : 16; color: sw.modelData; border { width: sw.here || sw.visualFocus ? 3 : 1; color: sw.here || sw.visualFocus ? Theme.ink : "#9BA1AB" } Behavior on radius { NumberAnimation { duration: Theme.ms(180) } } }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                    Pill { height: 32; fill: Theme.wash; text: "Andere"; onClicked: { colorDialog.selectedColor = page.mine.color; colorDialog.open() } }
                }
                Row {
                    spacing: 8
                    Pill { text: "Ins Lager"; fill: Theme.wash; onClicked: page.Window.window.go("werkstatt") }
                    Pill { text: "Kalibrieren"; fill: "#BCDFF3"; visible: page.active === 0; onClicked: page.Window.window.go("feinschliff") }
                    Pill { text: "Entnehmen"; fill: Theme.wash; visible: App.slotList.length > 1; onClicked: App.removeSlot(page.active) }
                }
            }
        }
    }

    // Rechts: Regal
    Item {
        anchors { left: left.right; leftMargin: 44; right: parent.right; rightMargin: 48; top: parent.top; topMargin: 26; bottom: parent.bottom }
        Field { id: search; width: parent.width; height: 54; placeholderText: App.materials.length + " Materialien durchsuchen, zum Beispiel „bambu matte“"; font.pixelSize: 18; background: Rectangle { radius: 27; color: "white"; border { width: 2; color: search.activeFocus ? Theme.ink : "transparent" } } leftPadding: 24 }
        Row {
            id: chips
            y: 68; spacing: 8
            Repeater {
                model: [["", "Alle"], ["PLA", "PLA"], ["PETG", "PETG"], ["ABS", "ABS"], ["ASA", "ASA"], ["TPU", "TPU"], ["PA", "Nylon"], ["PC", "PC"], ["PVA", "PVA"]]
                Pill { required property var modelData; text: modelData[1]; height: 36; outline: page.family !== modelData[0]; onClicked: page.family = modelData[0] }
            }
        }
        GridView {
            id: shelf
            anchors { fill: parent; topMargin: 120; bottomMargin: 104 }
            clip: true
            readonly property int cols: Math.max(2, Math.floor(width / 230))
            cellWidth: Math.floor(width / cols); cellHeight: 104
            model: page.found
            reuseItems: true
            delegate: T.Button {
                id: tile
                required property var modelData
                readonly property bool here: page.mine.id === modelData.id
                width: shelf.cellWidth - 12; height: shelf.cellHeight - 12
                Accessible.name: modelData.brand + " " + modelData.name
                onClicked: App.setSlotMaterial(page.active, modelData.id)
                required property int index
                Connections { target: page; function onWaveChanged() { up.play() } }
                transform: [Rise { id: up; order: tile.index % 24 / 2; from: 90 }, Translate { y: tile.hovered && !tile.down ? -4 : 0; Behavior on y { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.22 } } }]
                background: Rectangle {
                    radius: 14; color: tile.here ? Theme.ink : "white"
                    border { width: tile.visualFocus ? 3 : 0; color: "#2456E6" }
                    Behavior on color { ColorAnimation { duration: Theme.ms(160) } }
                }
                contentItem: Item {
                    Label { x: 16; y: 12; color: tile.here ? "#C9CDD6" : Theme.soft; text: tile.modelData.brand }
                    Text { x: 16; y: 32; width: parent.width - 32; elide: Text.ElideRight; text: tile.modelData.name; color: tile.here ? "white" : Theme.ink; font { family: Theme.display; pixelSize: 19; weight: 650 } }
                    Label {
                        x: 16; y: 60; font.pixelSize: 14
                        color: tile.modelData.level === "no" ? (tile.here ? "#FF9D8F" : Theme.bad) : tile.here ? "#C9CDD6" : Theme.soft
                        text: tile.modelData.level === "no" ? (tile.modelData.blocked ? "Passt nicht zu Düse oder Platte" : "Zu heiß für den " + App.printer.short) : Math.round(tile.modelData.values.nozzle) + " °C" + (tile.modelData.level === "care" ? ", mit Hinweis" : "")
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
            Label { visible: shelf.count === 0; width: 420; font.pixelSize: 18; text: "Nichts gefunden. Such nach Marke oder Sorte, oder nimm ein Profil der Marke „Generic“." }
        }
    }
    Pill {
        anchors { right: parent.right; rightMargin: 48; bottom: parent.bottom; bottomMargin: 28 }
        big: true; fill: "#FF7153"; ink: Theme.ink; text: "Weiter zum Rezept"
        onClicked: page.Window.window.go("rezept")
    }
}
