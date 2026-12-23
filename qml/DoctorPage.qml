import QtQuick
import QtQuick.Templates as T
import Lamina

Item {
    id: page
    readonly property var cases: [
        ["faeden", "Fäden", "Zwischen den Teilen hängen Haare.", "Meist ist das Filament feucht. Trocknen hilft oft mehr als jede Einstellung."],
        ["haftung", "Löst sich ab", "Das Teil rutscht oder kippt von der Platte.", "Wasch die Platte mit warmem Wasser und Spülmittel. Fingerfett ist die häufigste Ursache."],
        ["ecken", "Ecken heben ab", "Der Boden zieht sich nach oben.", "Zugluft vermeiden. ABS und ASA brauchen eine geschlossene Kammer."],
        ["fuss", "Elefantenfuß", "Die ersten Schichten stehen über.", "Prüf auch den Abstand der Düse zur Platte. Zu nah drückt die erste Schicht breit."],
        ["luecken", "Lücken in der Wand", "Linien fehlen oder sind dünn.", "Klickt der Extruder, kann die Düse verstopft sein. Reinige sie zuerst."],
        ["geister", "Geisterkonturen", "Neben Kanten sieht man Wellen.", "Steht der Drucker fest? Ein wackliger Tisch macht dieselben Wellen."],
        ["decke", "Löcher in der Decke", "Die Füllung scheint durch.", "Bei weniger als 15 % Füllung haben die Decklagen kaum Halt."],
        ["risse", "Schichten reißen", "Das Teil bricht zwischen den Lagen.", "Dreh das Teil, wenn die Kraft quer zu den Schichten zieht."],
        ["naht", "Raue Naht", "Eine Linie aus kleinen Pickeln.", "Ein gemessener Pressure Advance macht die Naht deutlich ruhiger."],
        ["stuetzen", "Stützen kleben fest", "Sie lassen sich kaum abbrechen.", "Oft geht es ganz ohne: Probier auf der Platte „Beste Lage finden“."],
        ["haengen", "Hängt durch", "Brücken und Überhänge sacken ab.", "Ab etwa 45 Grad braucht ein Überhang Stützen oder eine andere Lage."],
        ["masse", "Passt nicht", "Löcher sind zu eng.", "Miss zuerst den Flussfaktor im Feinschliff. Zu viel Fluss macht alle Löcher enger."]]
    property int at: 0
    property real cure: 0
    readonly property var now: cases[at]
    readonly property var plan: { App.settingList; App.slotList; return done ? kept : App.remedy(now[0]) }
    property var kept: []
    property bool done: false
    function enter() { title.play(); choose(at); for (let i = 0; i < wall.count; ++i) wall.itemAt(i).rise() }
    function choose(i) { heal.stop(); at = i; cure = 0; done = false }
    function apply() { kept = plan; done = true; App.applyRemedy(now[0]); if (App.calm) cure = 1; else heal.restart() }
    NumberAnimation { id: heal; target: page; property: "cure"; to: 1; duration: 1500; easing.type: Easing.InOutCubic }

    Column {
        x: 48; y: 18; spacing: 8
        LayerText { id: title; text: "Druckdoktor"; size: 58 }
        Label { width: 620; font.pixelSize: 18; text: "Was stimmt nicht? Klick auf das Bild, das deinem Druck ähnelt." }
    }
    Grid {
        id: gridBox
        readonly property real cw: (width - 3 * spacing) / 4
        readonly property real ch: (height - 2 * spacing) / 3
        anchors { left: parent.left; leftMargin: 48; right: card.left; rightMargin: 32; top: parent.top; topMargin: 134; bottom: parent.bottom; bottomMargin: 34 }
        columns: 4; spacing: 12
        Repeater {
            id: wall
            model: page.cases
            T.Button {
                id: tile
                required property var modelData
                required property int index
                readonly property bool here: page.at === index
                function rise() { up.play() }
                width: gridBox.cw; height: gridBox.ch
                Accessible.name: modelData[1] + ". " + modelData[2]
                onClicked: page.choose(index)
                transform: Rise { id: up; order: tile.index }
                scale: hovered && !here ? 1.03 : 1
                rotation: hovered && !here ? (index % 2 ? 0.8 : -0.8) : 0
                Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
                Behavior on rotation { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
                background: Rectangle { radius: 18; color: tile.here ? Theme.paper : "#73FFFFFF"; border { width: tile.here || tile.visualFocus ? 3 : 0; color: Theme.ink } Behavior on color { ColorAnimation { duration: Theme.ms(180) } } }
                contentItem: Item {
                    SymptomArt { anchors { fill: parent; margins: 12; bottomMargin: 38 } kind: tile.modelData[0]; lively: (tile.hovered || tile.here) && page.enabled }
                    Text { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 12 } width: parent.width - 16; horizontalAlignment: Text.AlignHCenter; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 12; text: tile.modelData[1]; color: Theme.ink; font { family: Theme.display; pixelSize: 17; weight: tile.here ? 750 : 600 } }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }
    Card {
        id: card
        anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 22; bottom: parent.bottom; bottomMargin: 34 }
        width: Math.min(420, page.width * 0.34); pad: 26
        Column {
            width: parent.width; spacing: 10
            SymptomArt { id: big; width: parent.width; height: Math.min(230, page.height * 0.27 - 24); kind: page.now[0]; bad: 1 - page.cure; lively: page.enabled }
            LayerText { text: page.now[1]; size: 32; slices: 6 }
            Label { width: parent.width; text: page.now[2] }
            Label { strong: true; topPadding: 4; text: page.done ? "Geändert" : page.plan.length ? "Das würde ich ändern" : "Hier ist schon alles ausgereizt" }
            Repeater {
                model: page.plan
                Item {
                    id: change
                    required property var modelData
                    required property int index
                    width: parent.width; height: 26
                    Label { width: parent.width * 0.5; elide: Text.ElideRight; wrapMode: Text.NoWrap; text: change.modelData.label }
                    Row {
                        anchors.right: parent.right; spacing: 8
                        Label { color: Theme.soft; font.strikeout: true; text: change.modelData.old.replace(".", ",") }
                        Label { strong: true; color: Theme.good; text: change.modelData.new.replace(".", ",") + (change.modelData.unit ? " " + change.modelData.unit : "") }
                    }
                }
            }
            Pill { visible: !page.done && page.plan.length > 0; big: true; text: "Übernehmen"; onClicked: page.apply() }
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Label { width: parent.width; text: page.now[3] }
            Label { width: parent.width; color: Theme.soft; font.pixelSize: 14; text: "Gilt für " + App.slotList[0].brand + " " + App.slotList[0].name + " am " + App.printer.short + ". Materialwerte bleiben gespeichert, der Rest gehört zum aktuellen Rezept." }
        }
    }
}
