import QtQuick
import QtQuick.Shapes

// Filamentspule von der Seite. Dreht sich beim Ueberfahren und bei Farbwechsel.
Item {
    id: root
    property color color: "#FF5A36"
    property real amount: 1
    property bool spinning: false
    property real turn: 0
    width: 120; height: width

    onColorChanged: kick()
    function kick() { if (!App.calm) spin.restart() }
    NumberAnimation on turn { id: spin; running: false; from: root.turn; to: root.turn + 200; duration: 1100; easing.type: Easing.OutBack }
    NumberAnimation on turn { running: root.spinning && !App.calm && !spin.running; from: root.turn % 360; to: root.turn % 360 + 360; duration: 5000; loops: Animation.Infinite }

    Rectangle { anchors.fill: parent; radius: width / 2; color: "#2B2E36" }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width * (0.5 + 0.42 * root.amount); height: width; radius: width / 2
        color: root.color
        Behavior on color { ColorAnimation { duration: Theme.ms(400) } }
        Behavior on width { NumberAnimation { duration: Theme.ms(500); easing.type: Easing.OutCubic } }
        Repeater {
            model: 5
            Rectangle {
                required property int index
                anchors.centerIn: parent
                width: parent.width * (0.95 - index * 0.09); height: width; radius: width / 2
                color: "transparent"
                border { width: 1; color: Qt.darker(root.color, 1.18) }
            }
        }
    }
    Item {
        anchors.fill: parent
        rotation: root.turn
        Repeater {
            model: 3
            Item {
                required property int index
                anchors.fill: parent
                rotation: index * 120
                Rectangle {
                    x: parent.width / 2 - width / 2; y: 0
                    width: parent.width * 0.11; height: parent.height * 0.36
                    color: "#2B2E36"
                }
            }
        }
        Rectangle { anchors.centerIn: parent; width: parent.width * 0.42; height: width; radius: width / 2; color: "#2B2E36" }
        Rectangle { anchors.centerIn: parent; width: parent.width * 0.2; height: width; radius: width / 2; color: "#DDE1E6" }
        Rectangle { x: parent.width / 2 - 2; y: parent.height * 0.32; width: 4; height: parent.height * 0.07; color: "#DDE1E6" }
    }
}
