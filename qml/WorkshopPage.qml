import QtQuick
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    property int at: 0
    readonly property var mine: App.spools[Math.min(at, App.spools.length - 1)]
    readonly property var sums: App.logbook.reduce((s, e) => ({ n: s.n + 1, h: s.h + e.seconds / 3600, g: s.g + e.grams, c: s.c + Math.max(0, e.cost) }), { n: 0, h: 0, g: 0, c: 0 })
    property bool counted: false
    function num(t) { return parseFloat(t.replace(",", ".")) }
    function enter() { title.play(); counted = false; count.restart(); for (let i = 0; i < racks.count; ++i) racks.itemAt(i).roll() }
    Timer { id: count; interval: 60; running: true; onTriggered: page.counted = true }

    Column {
        id: head
        x: 48; y: 18; spacing: 8
        LayerText { id: title; text: "Werkstatt"; size: 58 }
        Row {
            spacing: 34
            Repeater {
                model: [[Math.round(page.sums.n), "Drucke"], [Theme.de(page.sums.h, page.sums.h < 10 ? 1 : 0), "Stunden"], [Theme.de(page.sums.g / 1000, 2), "Kilogramm"], [Theme.de(page.sums.c, 2), "Euro Material"]]
                Column {
                    required property var modelData
                    Ticker { size: 40; text: page.counted ? modelData[0] : String(modelData[0]).replace(/\d/g, "0") }
                    Label { text: modelData[1] }
                }
            }
        }
    }

    // Spulenregal
    Column {
        id: rack
        anchors { left: parent.left; leftMargin: 48; top: head.bottom; topMargin: 26 }
        width: (parent.width - 96 - 36) * 0.52; spacing: 16
        Text { text: "Spulenlager"; color: Theme.ink; font { family: Theme.display; pixelSize: 27; weight: 700; letterSpacing: -0.4 } }
        Label { visible: App.spools.length === 0; width: parent.width; font.pixelSize: 18; text: "Trag deine Spulen ein. Lamina zieht nach jedem Druck das verbrauchte Material ab, warnt, wenn der Rest nicht reicht, und rechnet die Kosten aus." }
        ListView {
            id: racksView
            visible: App.spools.length > 0
            width: parent.width; height: 150; clip: true; orientation: ListView.Horizontal; spacing: 14
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: racksRow.width
            Row {
                id: racksRow
                spacing: 14
                Repeater {
                    id: racks
                    model: App.spools
                    T.Button {
                        id: sp
                        required property var modelData
                        required property int index
                        readonly property bool here: page.at === index
                        function roll() { if (!App.calm) rolling.restart() }
                        width: 112; height: 148
                        Accessible.name: modelData.brand + " " + modelData.name + ", noch " + Math.round(modelData.left) + " Gramm"
                        onClicked: page.at = index
                        transform: Translate { id: shift }
                        ParallelAnimation {
                            id: rolling
                            NumberAnimation { target: shift; property: "x"; from: 700; to: 0; duration: 700 + sp.index * 110; easing.type: Easing.OutCubic }
                            NumberAnimation { target: disc; property: "turn"; from: 900; to: 0; duration: 700 + sp.index * 110; easing.type: Easing.OutCubic }
                        }
                        contentItem: Item {
                            Spool { id: disc; width: 108; y: sp.here ? 0 : 8; color: sp.modelData.color; amount: sp.modelData.left / sp.modelData.total; spinning: sp.hovered; Behavior on y { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.2 } } }
                            Label { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom } strong: sp.here; font.underline: sp.visualFocus; color: sp.modelData.left < 60 ? Theme.bad : Theme.ink; text: Math.round(sp.modelData.left) + " g" }
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }
        }
        Card {
            visible: !!page.mine; width: parent.width
            Column {
                width: parent.width; spacing: 12
                Text { width: parent.width; elide: Text.ElideRight; text: page.mine ? page.mine.brand + " " + page.mine.name : ""; color: Theme.ink; font { family: Theme.display; pixelSize: 22; weight: 700 } }
                Row {
                    spacing: 10
                    Label { anchors.verticalCenter: parent.verticalCenter; text: "Rest" }
                    Field { id: rest; width: 84; height: 36; text: page.mine ? Math.round(page.mine.left) : ""; Accessible.name: "Rest in Gramm"; validator: RegularExpressionValidator { regularExpression: /\d{1,5}/ } onEditingFinished: App.setSpool(page.at, page.num(text), page.mine.price) }
                    Label { anchors.verticalCenter: parent.verticalCenter; text: "g   Preis" }
                    Field { width: 84; height: 36; text: page.mine ? Theme.de(page.mine.price, 2) : ""; Accessible.name: "Preis in Euro"; validator: RegularExpressionValidator { regularExpression: /\d{1,4}([.,]\d{1,2})?/ } onEditingFinished: App.setSpool(page.at, page.mine.left, page.num(text)) }
                    Label { anchors.verticalCenter: parent.verticalCenter; text: "€" }
                }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater { model: App.slotList.length; Pill { required property int index; enabled: !!page.mine && page.mine.here; text: App.printer.slots > 1 ? "In Platz " + (index + 1) + " einlegen" : "Einlegen"; onClicked: App.loadSpool(page.at, index) } }
                    Pill { fill: Theme.wash; ink: Theme.bad; text: "Aussortieren"; onClicked: App.removeSpool(page.at) }
                }
            }
        }
        Card {
            width: parent.width
            Column {
                width: parent.width; spacing: 10
                Label { width: parent.width; strong: true; text: "Eingelegtes Filament aufnehmen" }
                Row {
                    spacing: 8
                    Field { id: grams; width: 76; height: 36; text: "1000"; Accessible.name: "Gramm"; validator: RegularExpressionValidator { regularExpression: /\d{1,5}/ } }
                    Label { anchors.verticalCenter: parent.verticalCenter; text: "g für" }
                    Field { id: price; width: 76; height: 36; text: "20,00"; Accessible.name: "Preis"; validator: RegularExpressionValidator { regularExpression: /\d{1,4}([.,]\d{1,2})?/ } }
                    Label { anchors.verticalCenter: parent.verticalCenter; text: "€" }
                }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater {
                        model: App.slotList
                        T.Button {
                            id: add
                            required property var modelData
                            implicitWidth: cap.implicitWidth + 58; height: 40
                            Accessible.name: modelData.brand + " " + modelData.name + " aufnehmen"
                            enabled: page.num(grams.text) > 0
                            onClicked: { App.addSpool(modelData.id, modelData.color, page.num(grams.text), page.num(price.text) || 0); page.at = 0; racksView.contentX = 0 }
                            background: Rectangle { radius: 20; color: Theme.wash; border { width: add.visualFocus ? 2 : 0; color: Theme.ink } }
                            contentItem: Item {
                                Spool { x: 6; y: 5; width: 30; color: add.modelData.color; spinning: add.hovered }
                                Label { id: cap; x: 44; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.NoWrap; text: add.modelData.brand + " " + add.modelData.name }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                }
            }
        }
    }

    // Druckbuch
    Item {
        anchors { left: rack.right; leftMargin: 36; right: parent.right; rightMargin: 48; top: parent.top; topMargin: 24; bottom: parent.bottom }
        Text { id: bookTitle; text: "Druckbuch"; color: Theme.ink; font { family: Theme.display; pixelSize: 27; weight: 700; letterSpacing: -0.4 } }
        Label { visible: App.logbook.length === 0; y: 46; width: parent.width; font.pixelSize: 18; text: "Hier landet jeder Druck, den du speicherst oder sendest. Danach kannst du festhalten, wie er geworden ist." }
        ListView {
            id: log
            anchors { fill: parent; topMargin: 46 }
            clip: true; spacing: 10; bottomMargin: 30
            model: App.logbook
            delegate: Card {
                id: entry
                required property var modelData
                required property int index
                width: log.width; pad: 14; height: 128
                transform: Rise { id: rise; order: Math.min(8, entry.index); Component.onCompleted: play() }
                Image { width: 88; height: 88; source: entry.modelData.image; smooth: true; rotation: over.hovered && !App.calm ? -5 : 0; Behavior on rotation { SpringAnimation { spring: 4; damping: 0.2 } } }
                Column {
                    x: 104; width: parent.width - 104; spacing: 3
                    Text { width: parent.width - 30; elide: Text.ElideRight; text: entry.modelData.title; color: Theme.ink; font { family: Theme.display; pixelSize: 19; weight: 700 } }
                    Label { width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; color: Theme.soft; font.pixelSize: 14; text: Qt.formatDate(new Date(entry.modelData.when), "d.M.yyyy") + ", " + entry.modelData.recipe + ", " + entry.modelData.material }
                    Label { width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; font.pixelSize: 14; text: Theme.duration(entry.modelData.seconds) + ", " + Theme.de(entry.modelData.grams, 1) + " g" + (entry.modelData.cost >= 0 ? ", " + Theme.de(entry.modelData.cost, 2) + " €" : "") + ", " + entry.modelData.printer }
                    Row {
                        spacing: 6
                        Repeater {
                            model: [["gut", "Gelungen", Theme.good], ["geht", "Geht so", "#E08A00"], ["nix", "Misslungen", Theme.bad]]
                            Pill { required property var modelData; readonly property bool on: entry.modelData.rating === modelData[0]; height: 28; fill: on ? modelData[2] : Theme.wash; text: modelData[1]; font.pixelSize: 14; onClicked: { App.rateEntry(entry.index, on ? "" : modelData[0]); if (modelData[0] === "nix" && !on) page.Window.window.go("doktor") } }
                        }
                    }
                }
                Pill { anchors { right: parent.right; top: parent.top } width: 28; height: 28; fill: Theme.wash; text: "×"; Accessible.name: "Eintrag löschen"; onClicked: App.removeEntry(entry.index) }
                HoverHandler { id: over }
            }
        }
    }
}
