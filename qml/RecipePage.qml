import QtQuick
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    function enter() { title.play() }

    Column {
        id: head
        x: 48; y: 18; spacing: 8; width: 250
        LayerText { id: title; text: "Rezept"; size: 58 }
        Label { width: parent.width; text: "Wähl, was es werden soll. Die Kugel schiebt das Rezept in deine Richtung." }
    }
    ListView {
        id: list
        anchors { left: parent.left; leftMargin: 40; top: head.bottom; topMargin: 18; bottom: parent.bottom }
        width: 270; clip: true; bottomMargin: 28; spacing: 2
        model: App.recipes
        delegate: T.Button {
            id: row
            required property var modelData
            readonly property bool here: App.recipe.id === modelData.id
            width: list.width; height: 46
            Accessible.name: modelData.name + ". " + modelData.line
            onClicked: App.setRecipe(modelData.id)
            background: Rectangle { radius: 23; color: row.here ? Theme.ink : row.hovered ? "#33FFFFFF" : "transparent"; border { width: row.visualFocus ? 2 : 0; color: Theme.ink } Behavior on color { ColorAnimation { duration: Theme.ms(160) } } }
            contentItem: Text {
                leftPadding: row.here ? 22 : 12
                Behavior on leftPadding { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.25 } }
                text: row.modelData.name; color: row.here ? "white" : Theme.ink; verticalAlignment: Text.AlignVCenter
                font { family: Theme.display; pixelSize: 19; weight: row.here ? 700 : 550 }
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
    }

    Column {
        id: middle
        anchors { left: list.right; leftMargin: 40; right: side.left; rightMargin: 44; top: parent.top; topMargin: 22 }
        spacing: 14
        LayerText { text: App.recipe.name; size: 40; slices: 6 }
        Label { width: parent.width; font.pixelSize: 18; text: App.recipe.line }
        Item { width: 1; height: 8 }
        MixPad { id: pad; anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(parent.width - 40, (page.height - 300) / 0.9, 470) }
    }

    Card {
        id: side
        anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 22; bottom: parent.bottom; bottomMargin: 104 }
        width: 370; pad: 24
        Flickable {
            anchors.fill: parent
            contentHeight: sheet.height; clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: sheet
                width: parent.width; spacing: 14
                CrossSection { width: parent.width; height: App.expert ? 170 : 190 }
                Label { width: parent.width; color: Theme.soft; text: App.recipe.spiral ? "Eine einzige Wand, die sich nach oben schraubt." : App.recipe.walls + " Wände, " + App.recipe.infill.replace("%", " %") + " Füllung, Außenwand mit " + App.recipe.outer + "\u00a0mm\u2060/\u2060s." }
                Label { strong: true; text: "Schichthöhe" }
                Row {
                    spacing: 5
                    Repeater {
                        model: App.printer.layers
                        T.Button {
                            id: lay
                            required property real modelData
                            readonly property bool here: Math.abs(App.recipe.layer - modelData) < 0.001
                            width: 49; height: 60
                            Accessible.name: Theme.de(modelData, 2) + " Millimeter"
                            onClicked: App.setLayer(modelData)
                            background: Rectangle { radius: 10; color: lay.here ? Theme.ink : Theme.wash; border { width: lay.visualFocus ? 2 : 0; color: "#2456E6" } }
                            contentItem: Item {
                                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 26 - height; width: 28; height: lay.modelData * 66; radius: 3; color: lay.here ? App.slotList[0].color : "#9BA1AB" }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; y: 34; text: Theme.de(lay.modelData, 2); color: lay.here ? "white" : Theme.ink; font { family: Theme.body; pixelSize: 15 } }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                }
                Toggle { text: "Stützen, wo nötig"; checked: App.recipe.supports; enabled: !App.recipe.spiral; onToggled: App.setSupports(checked) }
                Toggle { text: "Rand für mehr Haftung"; checked: App.recipe.brim; onToggled: App.setBrim(checked) }
                Column {
                    visible: App.slotList.length > 1; width: parent.width; spacing: 4
                    Item { width: parent.width; height: 24; Label { strong: true; text: "Spülmenge" } Label { anchors.right: parent.right; text: Math.round(App.recipe.flush * 100) + " %" } }
                    Track { width: parent.width; from: 0.6; to: 1.6; stepSize: 0.05; value: App.recipe.flush; onMoved: App.setFlushMultiplier(value); Accessible.name: "Spülmenge" }
                    Label { width: parent.width; color: Theme.soft; font.pixelSize: 14; text: App.recipe.flush < 0.95 ? "Spart Material. Bei Hell nach Dunkel klappt das gut, umgekehrt kann die alte Farbe durchscheinen." : "100 % entspricht dem Standard von Anycubic." }
                }
                Column {
                    visible: App.expert; width: parent.width; spacing: 6
                    Repeater {
                        model: App.settingList
                        Column {
                            id: entry
                            required property var modelData
                            required property int index
                            width: parent.width; spacing: 6
                            Label { visible: entry.index === 0 || App.settingList[entry.index - 1].group !== entry.modelData.group; strong: true; topPadding: 8; text: entry.modelData.group }
                            Item {
                                width: parent.width; height: 36
                                Label { anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.label }
                                Pill { visible: entry.modelData.manual; anchors { right: value.left; rightMargin: 6; verticalCenter: parent.verticalCenter } height: 28; fill: Theme.wash; text: "Zurück"; onClicked: App.clearManual(entry.modelData.key) }
                                Field {
                                    id: value
                                    anchors { right: unit.left; rightMargin: 6 }
                                    width: 76; height: 34; leftPadding: 8; rightPadding: 8
                                    horizontalAlignment: TextInput.AlignRight
                                    text: entry.modelData.value
                                    font.weight: entry.modelData.manual ? 750 : 400
                                    Accessible.name: entry.modelData.group + " " + entry.modelData.label
                                    onEditingFinished: if (text !== entry.modelData.value) App.setManual(entry.modelData.key, text)
                                }
                                Label { id: unit; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 44; color: Theme.soft; font.pixelSize: 14; text: entry.modelData.unit }
                            }
                        }
                    }
                }
            }
        }
    }
    Pill {
        anchors { right: parent.right; rightMargin: 48; bottom: parent.bottom; bottomMargin: 28 }
        big: true; text: "Slicen und ansehen"
        enabled: App.scene.count > 0
        onClicked: page.Window.window.go("vorschau")
    }
}
