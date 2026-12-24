import QtQuick
import QtQuick.Templates as T
import Lamina

// Berater: ansehen, deuten, einstellen. Alles Gedeutete laesst sich korrigieren.
Rectangle {
    id: root
    property bool open: false
    readonly property var guide: App.guide
    readonly property var got: guide.insight
    readonly property bool known: got.kind !== undefined
    readonly property string kindName: known ? guide.kinds.find(k => k.value === got.kind).name : ""
    function show() { guide.reset(); wish.text = ""; open = true; title.play(); wish.forceActiveFocus() }
    function close() { guide.cancel(); open = false }
    function look() { guide.look(wish.text) }
    visible: y < parent.height
    y: open ? 0 : parent.height + 10
    width: parent.width; height: parent.height
    color: "#C9F2D9"
    Behavior on y { enabled: !App.calm; NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: e => e.accepted = true }
    Keys.onEscapePressed: close()

    LayerText {
        id: title
        x: 64; y: 22; size: 56
        text: guide.busy ? "Ich schau mal" : root.known ? root.kindName : "Was hast du vor?"
    }
    Pill { anchors { right: parent.right; rightMargin: 48; top: parent.top; topMargin: 30 } outline: true; text: "Schließen"; onClicked: root.close() }

    // Links: das Teil und der Wunsch
    Column {
        id: left
        readonly property real side: Math.min(400, root.height - 390)
        x: 64; y: 112; width: Math.max(340, side); spacing: 14
        Rectangle {
            width: left.side; height: width; radius: 24; color: "#F4F4F2"; clip: true
            border { width: 3; color: Theme.ink }
            Image { id: photo; anchors { fill: parent; margins: 14 } source: root.guide.sheet; fillMode: Image.PreserveAspectFit; opacity: status === Image.Ready ? 1 : 0; Behavior on opacity { NumberAnimation { duration: Theme.ms(400) } } }
            GrowingPrint { visible: photo.status !== Image.Ready; anchors { fill: parent; margins: 40 } goal: root.open ? 1 : 0; filament: App.slotList[0].color; scan: root.guide.busy }
            Item { // Abtasten, solange gerechnet wird
                id: scan
                property real t: 0
                visible: root.guide.busy && photo.status === Image.Ready
                width: parent.width; y: t * parent.height
                SequentialAnimation on t { running: scan.visible && !App.calm; loops: Animation.Infinite; NumberAnimation { from: 0; to: 1; duration: 1700; easing.type: Easing.InOutSine } NumberAnimation { from: 1; to: 0; duration: 1700; easing.type: Easing.InOutSine } }
                Rectangle { y: -30; width: parent.width; height: 60; color: "#FFC83D"; opacity: 0.25 }
                Rectangle { y: -2; width: parent.width; height: 4; color: Theme.ink }
            }
        }
        Row {
            spacing: 8
            Field { id: wish; width: left.width - ask.width - 8; height: 46; maximumLength: 300; placeholderText: "z. B. soll draußen 5 kg tragen"; Accessible.name: "Was hast du mit dem Teil vor?"; onAccepted: root.look() }
            Pill { id: ask; height: 46; text: root.guide.busy ? "Abbrechen" : root.known ? "Neu ansehen" : "Ansehen"; enabled: App.scene.count > 0; onClicked: root.guide.busy ? root.guide.cancel() : root.look() }
        }
        Flow {
            width: parent.width; spacing: 6
            Repeater {
                model: ["Nur zum Hinstellen", "Soll etwas tragen", "Hängt draußen", "Muss schnell gehen", "Soll schön werden"]
                Pill { required property string modelData; height: 32; outline: true; text: modelData; onClicked: wish.text = wish.text ? wish.text + ", " + modelData.charAt(0).toLowerCase() + modelData.slice(1) : modelData }
            }
        }
    }

    // Rechts, vor der Antwort
    Column {
        visible: !root.known
        anchors { left: left.right; leftMargin: 60; right: parent.right; rightMargin: 64; top: left.top }
        spacing: 24
        Label {
            width: Math.min(560, parent.width); font.pixelSize: 21
            text: root.guide.busy ? (root.guide.aiState === "ready" ? "Die KI sieht sich das Teil von vier Seiten an. Je nach PC dauert das ein paar Sekunden bis etwa eine Minute." : "Ich messe Wände, Überhänge und Standfläche.")
                                  : "Schreib in deinen Worten, was das Teil können soll, oder lass das Feld leer. Danach stellt Lamina Rezept, Wände, Füllung, Stützen und Rand ein und sagt dir, warum."
        }
        AiStatus { width: Math.min(460, parent.width) }
    }

    // Rechts, die Antwort
    Item {
        visible: root.known
        anchors { left: left.right; leftMargin: 48; right: parent.right; rightMargin: 64; top: left.top; bottom: parent.bottom; bottomMargin: 26 }
        Column {
            id: meaning
            width: parent.width; spacing: 12
            Label { width: parent.width; font.pixelSize: 17; text: (root.got.ai ? "Von der KI gedeutet" + (root.got.name ? ": „" + root.got.name + "“" : "") : "Ohne KI gedeutet, nach Dateiname, Form und deinem Wunsch") + ". Stimmt etwas nicht, ändere es hier." }
            Flow {
                width: parent.width; spacing: 8
                Choice { width: 190; height: 40; model: root.guide.kinds; currentIndex: root.guide.kinds.findIndex(k => k.value === root.got.kind); Accessible.name: "Art des Teils"; onActivated: i => root.guide.correct("kind", root.guide.kinds[i].value) }
                Repeater {
                    model: ["Nur ansehen", "Alltag", "Schwere Last"]
                    Pill { required property string modelData; required property int index; text: modelData; outline: root.got.load !== index; Accessible.checked: !outline; onClicked: root.guide.correct("load", index) }
                }
            }
            Flow {
                width: parent.width; spacing: 18
                Repeater {
                    model: [["fine", "Feine Details"], ["fit", "Muss genau passen"], ["hot", "Draußen oder heiß"], ["bendy", "Biegsam"]]
                    Toggle { required property var modelData; text: modelData[1]; checked: root.got[modelData[0]] ?? false; onToggled: root.guide.correct(modelData[0], checked) }
                }
            }
        }
        ListView {
            id: list
            anchors { top: meaning.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: foot.top; bottomMargin: 14 }
            clip: true; spacing: 8; boundsBehavior: Flickable.StopAtBounds
            model: root.guide.advice.reasons ?? []
            delegate: Rectangle {
                id: line
                required property var modelData
                required property int index
                width: ListView.view.width; height: words.height + 24; radius: 18; color: Theme.paper
                transform: Rise { id: rise; order: line.index; from: 60 }
                Component.onCompleted: rise.play()
                Column {
                    id: words
                    x: 20; y: 12; width: parent.width - 40; spacing: 2
                    Text { width: parent.width; text: line.modelData.title; color: Theme.ink; font { family: Theme.display; pixelSize: 20; weight: 700 } }
                    Label { width: parent.width; text: line.modelData.why }
                }
            }
            footer: Item {
                width: ListView.view.width; height: hint.visible ? hint.height + 8 : 0
                Rectangle {
                    id: hint
                    visible: (root.guide.advice.material ?? "") !== ""
                    y: 8; width: parent.width; height: Math.max(text.height, swap.height) + 28; radius: 18; color: "#FFC83D"
                    Column {
                        id: text
                        x: 20; anchors.verticalCenter: parent.verticalCenter; width: parent.width - swap.width - 56; spacing: 2
                        Text { text: "Besseres Filament"; color: Theme.ink; font { family: Theme.display; pixelSize: 20; weight: 700 } }
                        Label { width: parent.width; text: root.guide.advice.materialWhy ?? "" }
                    }
                    Pill { id: swap; anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter } text: root.guide.advice.material ?? ""; Accessible.description: "Dieses Filament einlegen"; onClicked: root.guide.useMaterial() }
                }
            }
        }
        Row {
            id: foot
            anchors { right: parent.right; bottom: parent.bottom }
            spacing: 12
            Label { visible: !root.guide.canRevert; anchors.verticalCenter: parent.verticalCenter; text: App.scene.count > 1 ? "Das Rezept gilt für alle Teile auf der Platte." : "" }
            Pill { visible: root.guide.canRevert; big: true; outline: true; text: "Zurücknehmen"; onClicked: root.guide.revert() }
            Pill { big: true; text: root.guide.canRevert ? "Slicen und ansehen" : "So einstellen"; onClicked: { if (!root.guide.canRevert) root.guide.apply(); else { root.open = false; root.Window.window.go("vorschau") } } }
        }
    }
}
