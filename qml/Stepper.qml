import QtQuick

// Kleiner Zaehler. Unterhalb des Minimums heisst "wie im Rezept".
Row {
    id: root
    property int value: 0
    property int from: 1
    property int to: 12
    property int recipe: 3
    signal picked(int value)
    spacing: 6
    Pill { width: 34; height: 34; fill: Theme.wash; text: "−"; Accessible.name: "Weniger"; onClicked: root.picked(root.value === 0 ? Math.max(root.from, root.recipe - 1) : root.value > root.from ? root.value - 1 : 0) }
    Item { width: 58; height: 34
        Ticker { visible: root.value > 0; anchors.centerIn: parent; size: 22; text: root.value }
        Label { visible: root.value === 0; anchors.centerIn: parent; color: Theme.soft; text: "Rezept" } }
    Pill { width: 34; height: 34; fill: Theme.wash; text: "+"; Accessible.name: "Mehr"; onClicked: root.picked(Math.min(root.to, (root.value || root.recipe) + 1)) }
}
