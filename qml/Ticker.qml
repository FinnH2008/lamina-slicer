import QtQuick

// Zahl, deren Ziffern wie bei einem Zaehlwerk rollen.
Item {
    id: root
    property string text
    property color color: Theme.ink
    property real size: 40
    implicitWidth: row.width
    implicitHeight: Math.ceil(size * 1.14)
    clip: true
    Accessible.role: Accessible.StaticText
    Accessible.name: text
    component Glyph: Text { color: root.color; height: root.implicitHeight; verticalAlignment: Text.AlignVCenter; font { family: Theme.display; pixelSize: root.size; weight: 750; letterSpacing: -root.size * 0.02 } }
    Glyph { id: probe; text: "0"; visible: false }
    Row {
        id: row
        Repeater {
            model: root.text.length
            Item {
                id: cell
                required property int index
                readonly property string ch: root.text.charAt(index)
                readonly property bool digit: ch >= "0" && ch <= "9"
                property real at: digit ? parseInt(ch) : 0
                Behavior on at { enabled: !App.calm; NumberAnimation { duration: 520 + cell.index * 90; easing.type: Easing.OutBack; easing.overshoot: 0.7 } }
                width: other.width; height: root.implicitHeight
                Glyph { id: other; visible: !cell.digit; text: cell.ch === " " ? "\u00a0" : cell.ch }
                Repeater {
                    model: cell.digit ? 2 : 0
                    Glyph {
                        required property int index
                        readonly property int n: Math.floor(cell.at) + index
                        x: (cell.width - width) / 2
                        text: (n % 10 + 10) % 10
                        y: (n - cell.at) * root.implicitHeight
                    }
                }
            }
        }
    }
}
