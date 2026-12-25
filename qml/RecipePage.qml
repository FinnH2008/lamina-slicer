import QtQuick
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    property string filter: ""
    readonly property var shownSettings: App.settingList.filter(s => (s.group + " " + s.label).toLowerCase().includes(filter.trim().toLowerCase()))
    function enter() { title.play(); slab.play() }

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
        MixPad { id: pad; anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(parent.width - 40, (page.height - 412) / 0.9, 440) }
        Item { width: 1; height: 34 }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
            Pill { fill: "#C9F2D9"; text: "Perfekt einstellen"; enabled: App.scene.count > 0; onClicked: page.Window.window.advise(); Accessible.description: "Lamina schaut sich das Teil an und schlägt Werte vor" }
            Pill { text: "Rezept-Rennen"; enabled: App.scene.count > 0; onClicked: race.start(); Accessible.description: "Vier Rezepte im Vergleich" }
            Pill { visible: App.recipe.own; outline: true; text: "Rezept löschen"; onClicked: App.deleteRecipe(App.recipe.id) }
        }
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
                CrossSection { id: slab; width: parent.width; height: Math.max(110, Math.min(170, page.height * 0.2)) }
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
                Label { strong: true; text: "Schrägen" }
                Tabs {
                    id: slopes
                    width: parent.width; enabled: !App.recipe.spiral; opacity: enabled ? 1 : 0.4
                    names: ["Stufen", "Folgen", "Glatt"]
                    Component.onCompleted: at = App.recipe.slopes
                    onAtChanged: if (at !== App.recipe.slopes) App.setManual("lamina_slopes", String(at))
                    Connections { target: App; function onRecipeChanged() { slopes.at = App.recipe.slopes } }
                }
                Rectangle {
                    width: parent.width; height: 116; radius: 14; color: Theme.wash
                    SlopeArt { anchors { fill: parent; margins: 8 } mode: slopes.at; lively: page.enabled }
                }
                Label {
                    width: parent.width; color: Theme.soft
                    text: App.recipe.spiral ? "Im Spiralmodus gibt es keine Schrägen von oben."
                        : ["Schrägen bleiben gestuft. Am schnellsten.", "Die Düse hebt und senkt sich mit der Fläche. Kostet kaum Zeit.", "Nach den Stufen fährt die Düse schräg hinauf und zieht auf dem Rückweg eine glatte Haut darüber. Bis etwa 30 Grad, noch ein Versuch: Bleib beim ersten Mal dabei."][slopes.at]
                }
                Toggle { text: "Feinere Schichten an Rundungen"; checked: App.recipe.adaptive; enabled: !App.recipe.spiral; onToggled: App.setManual("lamina_adaptive", checked ? "1" : "0") }
                Label { strong: true; text: "Halt" }
                Toggle { text: "Stützen, wo nötig"; checked: App.recipe.supports; enabled: !App.recipe.spiral; onToggled: App.setSupports(checked) }
                Toggle { text: "Rand für mehr Haftung"; checked: App.recipe.brim; onToggled: App.setBrim(checked) }
                Label { strong: true; text: "Flache Decke und Wände" }
                Toggle { text: "Decke glatt bügeln"; checked: App.recipe.ironing; onToggled: App.setManual("ironing_type", checked ? "topmost" : "no ironing") }
                Toggle { text: "Naht sanft auslaufen lassen"; checked: App.recipe.scarf; onToggled: App.setManual("seam_slope_type", checked ? "external" : "none") }
                Toggle { text: "Raue, griffige Haut"; checked: App.recipe.fuzzy; onToggled: App.setManual("fuzzy_skin", checked ? "external" : "none") }
                Label { strong: true; text: "Als eigenes Rezept behalten" }
                Row {
                    spacing: 8
                    Field { id: own; width: sheet.width - keep.width - 8; height: 40; placeholderText: "Name"; maximumLength: 28; onAccepted: keep.clicked() }
                    Pill { id: keep; text: "Speichern"; enabled: own.text.trim() !== ""; onClicked: { App.saveRecipe(own.text); own.text = "" } }
                }
                Column {
                    visible: App.slotList.length > 1; width: parent.width; spacing: 4
                    Item { width: parent.width; height: 24; Label { strong: true; text: "Spülmenge" } Label { anchors.right: parent.right; text: Math.round(App.recipe.flush * 100) + " %" } }
                    Track { width: parent.width; from: 0.6; to: 1.6; stepSize: 0.05; value: App.recipe.flush; onMoved: App.setFlushMultiplier(value); Accessible.name: "Spülmenge" }
                    Label { width: parent.width; color: Theme.soft; font.pixelSize: 14; text: App.recipe.flush < 0.95 ? "Spart Material. Bei Hell nach Dunkel klappt das gut, umgekehrt kann die alte Farbe durchscheinen." : "100 % entspricht dem Standard von Anycubic." }
                }
                Column {
                    visible: App.expert; width: parent.width; spacing: 6
                    Field { width: parent.width; height: 40; placeholderText: App.settingList.length + " Werte durchsuchen"; onTextEdited: page.filter = text }
                    Repeater {
                        model: page.shownSettings
                        Column {
                            id: entry
                            required property var modelData
                            required property int index
                            readonly property bool pick: entry.modelData.options.length > 0
                            width: parent.width; spacing: 6
                            Label { visible: entry.index === 0 || page.shownSettings[entry.index - 1].group !== entry.modelData.group; strong: true; topPadding: 8; text: entry.modelData.group }
                            Item {
                                width: parent.width; height: 36
                                Label { anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.label }
                                Pill { visible: entry.modelData.manual; anchors { right: entry.pick ? choice.left : value.left; rightMargin: 6; verticalCenter: parent.verticalCenter } height: 28; fill: Theme.wash; text: "Zurück"; onClicked: App.clearManual(entry.modelData.key) }
                                Choice {
                                    id: choice
                                    visible: entry.pick; anchors.right: parent.right; width: 150
                                    model: entry.modelData.options
                                    currentIndex: entry.modelData.options.findIndex(o => o.value === entry.modelData.value)
                                    Accessible.name: entry.modelData.label
                                    onActivated: i => App.setManual(entry.modelData.key, entry.modelData.options[i].value)
                                }
                                Field {
                                    id: value
                                    visible: !entry.pick
                                    anchors { right: unit.left; rightMargin: 6 }
                                    width: 76; height: 34; leftPadding: 8; rightPadding: 8
                                    horizontalAlignment: TextInput.AlignRight
                                    text: entry.modelData.value
                                    font.weight: entry.modelData.manual ? 750 : 400
                                    Accessible.name: entry.modelData.group + " " + entry.modelData.label
                                    onEditingFinished: if (text !== entry.modelData.value) App.setManual(entry.modelData.key, text)
                                }
                                Label { id: unit; visible: !entry.pick; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 44; color: Theme.soft; font.pixelSize: 14; text: entry.modelData.unit }
                            }
                            Label { visible: entry.modelData.help !== "" && entry.modelData.manual; width: parent.width; color: Theme.soft; font.pixelSize: 14; text: entry.modelData.help }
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
    RaceSheet { id: race }
}
