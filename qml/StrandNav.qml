import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import Lamina

// Navigation als Filamentstrang. Die Duese faehrt zur aktuellen Station.
Item {
    id: root
    property string page
    property var steps
    property color tone: Theme.ink
    readonly property var names: ({ platte: "Platte", material: "Material", rezept: "Rezept", vorschau: "Vorschau", drucken: "Drucken" })
    readonly property int at: steps.indexOf(page)
    readonly property color filament: App.slotList[0].color
    signal equip()
    signal picked(string page)

    Behavior on tone { ColorAnimation { duration: Theme.ms(400) } }

    T.Button {
        id: logo
        x: 32; height: parent.height; width: word.width + 20
        Accessible.name: "Lamina, zur Startseite"
        onClicked: root.picked("start")
        contentItem: Item {
            Column {
                y: 27; spacing: 3
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        width: [16, 26, 22, 30][index]; height: 6; radius: 3; color: root.tone
                        x: logo.hovered ? [6, 0, 4, 0][index] : 0
                        Behavior on x { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
                    }
                }
            }
            Text { id: word; leftPadding: 40; y: 24; text: "Lamina"; color: root.tone; font { family: Theme.display; pixelSize: 27; weight: 750; letterSpacing: -0.8 } }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    Item {
        id: strand
        readonly property real gap: width / (root.steps.length - 1)
        anchors { left: logo.right; leftMargin: 62; right: tools.left; rightMargin: 62 }
        height: parent.height
        property real pos: root.at < 0 ? -0.32 : root.at
        Behavior on pos { enabled: !App.calm; SpringAnimation { spring: 2.2; damping: 0.3; epsilon: 0.001 } }

        Rectangle { y: 33; width: parent.width; height: 3; radius: 2; color: root.tone; opacity: 0.28 }
        // Das Filament haengt durch, solange die Duese unterwegs ist, und schwingt nach.
        property real sag: Math.max(-1, Math.min(1, (root.at < 0 ? -0.32 : root.at) - pos)) * 26
        Behavior on sag { enabled: !App.calm; SpringAnimation { spring: 6; damping: 0.12; epsilon: 0.05 } }
        Repeater {
            model: [[9, root.tone], [7, root.filament]]
            Shape {
                id: cord
                required property var modelData
                readonly property real x0: -strand.gap * 0.32
                readonly property real x1: Math.max(x0 + 0.1, strand.pos * strand.gap)
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: cord.modelData[0]; strokeColor: cord.modelData[1]; fillColor: "transparent"; capStyle: ShapePath.RoundCap
                    startX: cord.x0; startY: 34.5
                    PathCubic { x: cord.x1; y: 34.5; control1X: cord.x0 + (cord.x1 - cord.x0) * 0.35; control1Y: 34.5 + strand.sag; control2X: cord.x0 + (cord.x1 - cord.x0) * 0.65; control2Y: 34.5 - strand.sag * 0.8 }
                }
            }
        }

        Repeater {
            model: root.steps
            T.Button {
                id: stop
                required property string modelData
                required property int index
                readonly property bool here: root.at === index
                x: index * strand.gap - width / 2
                width: Math.min(96, strand.gap - 4); height: strand.height
                Accessible.name: root.names[modelData]
                onClicked: root.picked(modelData)
                contentItem: Item {
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 34 - height / 2
                        width: stop.hovered || stop.visualFocus ? 18 : 12; height: width; radius: width / 2
                        color: root.tone
                        opacity: stop.here ? 0 : 1
                        Behavior on width { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 52
                        text: root.names[stop.modelData]
                        color: root.tone
                        font { family: Theme.body; pixelSize: 15; weight: stop.here ? 750 : 450; underline: stop.visualFocus }
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }

        // Duese, legt sich in die Kurve
        Item {
            rotation: Math.max(-16, Math.min(16, strand.sag * 0.6))
            x: strand.pos * strand.gap
            y: 34
            visible: root.at >= 0 || strand.pos > -0.3
            Rectangle { x: -12; y: -28; width: 24; height: 17; radius: 5; color: root.tone }
            Shape {
                x: -9; y: -12; width: 18; height: 13
                ShapePath {
                    fillColor: root.tone; strokeWidth: -1
                    startX: 0; startY: 0
                    PathLine { x: 18; y: 0 }
                    PathLine { x: 12; y: 11 }
                    PathLine { x: 6; y: 11 }
                    PathLine { x: 0; y: 0 }
                }
            }
        }
    }

    Row {
        id: tools
        anchors { right: parent.right; rightMargin: 32; verticalCenter: parent.verticalCenter }
        spacing: 14
        Toggle { text: "Profi"; tone: root.tone; textColor: root.tone; checked: App.expert; onToggled: App.expert = checked; anchors.verticalCenter: parent.verticalCenter }
        Repeater {
            model: [["werkstatt", "Werkstatt"], ["doktor", "Doktor"]]
            Pill { required property var modelData; anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; fill: root.tone; ink: Theme.contrast(root.tone); outline: root.page !== modelData[0]; onClicked: root.picked(modelData[0]) }
        }
        Pill {
            text: App.printer.short + ", " + Theme.de(App.hardware.nozzle, App.hardware.nozzle === 0.25 ? 2 : 1)
            fill: root.tone; outline: true
            onClicked: root.equip()
            Accessible.description: "Düse, Druckplatte und Drucker wechseln"
        }
    }
}
