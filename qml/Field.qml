import QtQuick
import QtQuick.Templates as T

T.TextField {
    id: root
    implicitHeight: 42
    implicitWidth: 200
    leftPadding: 14; rightPadding: 14
    color: Theme.ink
    placeholderTextColor: Theme.soft
    selectionColor: "#B9CBFF"; selectedTextColor: Theme.ink
    selectByMouse: true
    verticalAlignment: TextInput.AlignVCenter
    font { family: Theme.body; pixelSize: 15 }
    Accessible.name: placeholderText
    background: Rectangle {
        radius: 10
        color: Theme.wash
        border { width: 2; color: root.activeFocus ? Theme.ink : "transparent" }
    }
    Text {
        anchors { fill: parent; leftMargin: root.leftPadding; rightMargin: root.rightPadding }
        visible: root.text === "" && root.preeditText === ""
        text: root.placeholderText
        color: root.placeholderTextColor
        font: root.font
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
}
