import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T

// Navigation als Filamentstrang. Die Duese faehrt zur aktuellen Station.
Item {
    id: root
    property string page
    property var steps
    property color tone: Theme.ink
    readonly property var names: ({ platte: "Platte", material: "Material", rezept: "Rezept", vorschau: "Vorschau", drucken: "Drucken" })
    readonly property int at: steps.indexOf(page)
    readonly property color filament: App.slotList[0].color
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
        anchors { left: logo.right; leftMargin: 84; right: tools.left; rightMargin: 80 }
        height: parent.height
        property real pos: root.at < 0 ? -0.32 : root.at
        Behavior on pos { enabled: !App.calm; SpringAnimation { spring: 2.2; damping: 0.3; epsilon: 0.001 } }

        Rectangle { y: 33; width: parent.width; height: 3; radius: 2; color: root.tone; opacity: 0.28 }
        Rectangle { y: 31; x: -strand.gap * 0.32; width: Math.max(0, strand.pos * strand.gap - x); height: 7; radius: 4; color: root.filament; border { width: 1; color: root.tone } }

        Repeater {
            model: root.steps
            T.Button {
                id: stop
                required property string modelData
                required property int index
                readonly property bool here: root.at === index
                x: index * strand.gap - width / 2
                width: 96; height: strand.height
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

        // Duese
        Item {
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
        spacing: 20
        Toggle { text: "Profi"; tone: root.tone; textColor: root.tone; checked: App.expert; onToggled: App.expert = checked; anchors.verticalCenter: parent.verticalCenter }
        Pill {
            text: App.printer.short
            fill: root.tone; outline: true
            onClicked: root.picked("start")
            Accessible.description: "Drucker wechseln"
        }
    }
}
