import QtQuick
import Lamina

Item {
    id: page
    readonly property var mat: App.slotList[0]
    readonly property var temp: calib("temp")
    readonly property var pa: calib("pa")
    readonly property var flow: calib("flow")
    readonly property var skin: calib("skin")
    function calib(kind) { App.slotList; App.printer; return App.calibration(kind) }
    signal entered()
    function enter() { title.play(); entered() }
    function num(t) { return parseFloat(t.replace(",", ".")) }
    function begin(kind) { App.sliceCalibration(kind); page.Window.window.go("vorschau") }

    Column {
        x: 48; y: 14; spacing: 8
        LayerText { id: title; text: "Feinschliff"; size: 66 }
        Label { width: Math.min(760, page.width - 96); font.pixelSize: 18; text: "Profile sind ein guter Start, Messwerte sind besser. Vier kleine Drucke machen aus „" + page.mat.brand + " " + page.mat.name + "“ ein Profil für genau deinen " + App.printer.short + "." }
    }

    component Test: Card {
        id: test
        property int order: 0
        transform: Rise { id: up; order: test.order * 2; from: 120 }
        Connections { target: page; function onEntered() { up.play() } }
        property string name
        property string what
        property string kind
        property bool possible: true
        default property alias body: slotBox.data
        property alias art: artBox.data
        width: (page.width - 96 - 54) / 4
        height: page.height - 200
        Column {
            width: parent.width; spacing: 10
            Item { id: artBox; width: parent.width; height: Math.max(36, Math.min(test.height * 0.24, test.height - 386)) }
            Text { width: parent.width; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 18; text: test.name; color: Theme.ink; font { family: Theme.display; pixelSize: 26; weight: 700; letterSpacing: -0.4 } }
            Label { width: parent.width; text: test.what }
            Pill { text: "Testdruck vorbereiten"; enabled: test.possible && App.engineReady; onClicked: page.begin(test.kind) }
            Column { id: slotBox; width: parent.width; spacing: 10; topPadding: 6 }
        }
    }

    Row {
        x: 48; y: 176; spacing: 18
        Test {
            name: "Temperatur"; kind: "temp"; order: 0
            what: "Acht Stufen, unten " + page.temp.start + " °C, nach oben je 5 °C kühler. Nimm die Stufe mit sauberer Brücke, wenig Fäden und fester Schichthaftung."
            art: Row {
                anchors.centerIn: parent; spacing: 5
                Repeater { model: 8; Rectangle { required property int index; anchors.verticalCenter: parent.verticalCenter; width: Math.min(26, (page.width - 150) / 4 / 8 - 10); height: Math.min(62, parent.parent.height * 0.8); radius: 8; color: Qt.hsva(0.02 + index * 0.075, 0.75, 1, 1); scale: hover0.hovered ? 1.12 - Math.abs(index - 3.5) * 0.03 : 1; Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.15 } } } }
                HoverHandler { id: hover0 }
            }
            Label { strong: true; text: "Beste Stufe, von unten" }
            Flow {
                width: parent.width; spacing: 6
                Repeater { model: 8; Pill { required property int index; readonly property int t: page.temp.start - 5 * index; width: 46; height: 36; fill: page.temp.current === t ? Theme.ink : Theme.wash; text: t; Accessible.name: t + " Grad übernehmen"; onClicked: App.saveTuning("nozzle", t) } }
            }
        }
        Test {
            name: "Pressure Advance"; kind: "pa"; order: 1; possible: page.pa.possible
            what: page.pa.possible ? "Gleicht den Druck in der Düse an den Ecken aus. Such die Höhe, auf der die Ecken weder ausbeulen noch einfallen." : "Für dieses Material nutzt der Drucker keinen Pressure Advance."
            art: Item {
                anchors.fill: parent
                property real t: 0
                id: corner
                SequentialAnimation on t { running: page.enabled && !App.calm; loops: Animation.Infinite; NumberAnimation { to: 1; duration: 1800; easing.type: Easing.InOutSine } NumberAnimation { to: 0; duration: 1800; easing.type: Easing.InOutSine } }
                Repeater {
                    model: 5
                    Rectangle {
                        required property int index
                        anchors.centerIn: parent
                        width: 46 + index * 26; height: Math.min(corner.height, 26 + index * 14); color: "transparent"
                        radius: 3 + corner.t * 13
                        border { width: 5; color: index % 2 ? Theme.ink : App.slotList[0].color }
                    }
                }
            }
            Label { strong: true; text: "Höhe mit den besten Ecken" }
            Row {
                spacing: 8; enabled: page.pa.possible
                Field { id: height_; width: parent.parent.width - 126; placeholderText: "in mm"; validator: RegularExpressionValidator { regularExpression: /\d{1,2}([.,]\d)?/ } }
                Pill { text: "Übernehmen"; enabled: page.num(height_.text) > 0 && page.num(height_.text) <= 50; onClicked: App.saveTuning("pa", Math.round((page.pa.start + page.pa.step * Math.min(9, Math.floor((page.num(height_.text) - 0.001) / page.pa.band))) * 10000) / 10000) }
            }
            Label { color: Theme.soft; text: "Aktuell " + Theme.de(page.pa.current, 3) }
        }
        Test {
            name: "Flussfaktor"; kind: "flow"; order: 2
            what: "Druckt einen Würfel mit nur einer Wand. Miss sie mit dem Messschieber an allen vier Seiten in halber Höhe und nimm den Durchschnitt."
            art: Item {
                anchors.fill: parent
                Rectangle { anchors.centerIn: parent; width: 22; height: parent.height * 0.8; radius: 6; color: App.slotList[0].color }
                Repeater {
                    model: 2
                    Rectangle {
                        required property int index
                        readonly property real open: caliper.hovered ? 12 : 26
                        x: parent.width / 2 + (index ? open : -open - width); y: parent.height * 0.2
                        width: 14; height: parent.height * 0.75; radius: 3; color: Theme.ink
                        Behavior on x { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.2 } }
                    }
                }
                HoverHandler { id: caliper }
            }
            Label { strong: true; text: "Wandstärke, Ziel " + Theme.de(page.flow.width, 2) + " mm" }
            Row {
                spacing: 8
                Field { id: wall; width: parent.parent.width - 126; placeholderText: "in mm"; validator: RegularExpressionValidator { regularExpression: /[01]([.,]\d{1,3})?/ } }
                Pill { text: "Übernehmen"; enabled: page.num(wall.text) > 0.25 && page.num(wall.text) < 0.8; onClicked: App.saveTuning("ratio", Math.round(page.flow.current * page.flow.width / page.num(wall.text) * 1000) / 1000) }
            }
            Label { color: Theme.soft; text: "Aktuell " + Theme.de(page.flow.current, 3) }
        }
        Test {
            name: "Glatte Schräge"; kind: "skin"; order: 3
            what: "Fünf Rampen, nach rechts mit immer mehr Material. Nimm die glatteste. Bleib beim Druck dabei."
            art: SlopeArt { anchors.fill: parent; mode: 2; lively: page.enabled }
            Label { strong: true; text: "Glatteste Rampe, von links" }
            Flow {
                width: parent.width; spacing: 6
                Repeater { model: 5; Pill { required property int index; readonly property real v: Math.round((page.skin.start + page.skin.step * index) * 10) / 10; width: 34; height: 36; fill: Math.abs(page.skin.current - v) < 0.05 ? Theme.ink : Theme.wash; text: index + 1; Accessible.name: "Rampe " + (index + 1) + " übernehmen"; onClicked: App.saveTuning("skin", v) } }
            }
            Label { width: parent.width; color: Theme.soft; text: "Aktuell " + Theme.de(page.skin.current, 1) + "-fach" }
        }
    }
    Pill { anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 30 } visible: Object.keys(page.mat.tuned).length > 0; outline: true; text: "Messwerte verwerfen"; onClicked: App.clearTuning() }
}
