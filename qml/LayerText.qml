import QtQuick

// Ueberschrift, die sich aus Schichten zusammenschiebt.
Item {
    id: root
    property string text
    property color color: Theme.ink
    property real size: 64
    property int slices: 9
    property real wrapWidth: 0
    property real shown: 0
    implicitWidth: probe.width
    implicitHeight: probe.height
    Accessible.role: Accessible.Heading
    Accessible.name: text

    function play() { anim.stop(); shown = 0; anim.start() }
    Component.onCompleted: play()
    onTextChanged: play()
    NumberAnimation { id: anim; target: root; property: "shown"; to: 1; duration: Theme.ms(900); easing.type: Easing.OutCubic }

    component Line: Text {
        text: root.text
        color: root.color
        width: root.wrapWidth > 0 ? root.wrapWidth : implicitWidth
        wrapMode: root.wrapWidth > 0 ? Text.WordWrap : Text.NoWrap
        lineHeight: 0.92
        font { family: Theme.display; pixelSize: root.size; weight: 750; letterSpacing: -root.size * 0.025 }
    }
    Line { id: probe; visible: false }
    Repeater {
        model: root.shown < 1 ? root.slices : 1
        Item {
            id: slice
            required property int index
            readonly property int n: root.shown < 1 ? root.slices : 1
            readonly property int fromBottom: n - 1 - index
            // Untere Schichten kommen zuerst an, abwechselnd von links und rechts.
            readonly property real t: Math.max(0, Math.min(1, root.shown * 2 - fromBottom / n))
            clip: n > 1
            y: Math.floor(index * root.implicitHeight / n)
            width: root.implicitWidth + 4
            height: Math.floor((index + 1) * root.implicitHeight / n) - y
            x: n === 1 ? 0 : (1 - t) * (1 - t) * (index % 2 ? 90 : -90)
            opacity: n === 1 ? 1 : Math.min(1, t * 2)
            Line { y: -slice.y }
        }
    }
}
