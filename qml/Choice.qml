import QtQuick
import QtQuick.Templates as T

T.ComboBox {
    id: root
    implicitHeight: 34; implicitWidth: 170
    leftPadding: 12; rightPadding: 26
    textRole: "name"; valueRole: "value"
    background: Rectangle { radius: 10; color: Theme.wash; border { width: 2; color: root.visualFocus || root.popup.visible ? Theme.ink : "transparent" } }
    contentItem: Text { text: root.displayText; elide: Text.ElideRight; color: Theme.ink; verticalAlignment: Text.AlignVCenter; font: root.font }
    font { family: Theme.body; pixelSize: 15 }
    indicator: Text { x: root.width - 20; anchors.verticalCenter: parent.verticalCenter; text: "▾"; color: Theme.soft; font.pixelSize: 13; rotation: root.popup.visible ? 180 : 0; Behavior on rotation { NumberAnimation { duration: Theme.ms(180) } } }
    delegate: T.ItemDelegate {
        id: row
        required property var modelData
        required property int index
        width: ListView.view.width; height: 36
        highlighted: root.highlightedIndex === index
        contentItem: Text { leftPadding: 12; text: row.modelData.name; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter; color: Theme.ink; font { family: Theme.body; pixelSize: 15; weight: root.currentIndex === row.index ? 700 : 400 } }
        background: Rectangle { radius: 8; color: row.highlighted ? Theme.wash : "transparent" }
    }
    popup: T.Popup {
        y: root.height + 4; width: Math.max(root.width, 210); height: Math.min(contentItem.implicitHeight + 12, 330); padding: 6
        contentItem: ListView { clip: true; implicitHeight: contentHeight; model: root.delegateModel; currentIndex: root.highlightedIndex }
        background: Rectangle { radius: 12; color: "white"; border { width: 2; color: Theme.ink } }
        enter: Transition { NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Theme.ms(140); easing.type: Easing.OutCubic } }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
