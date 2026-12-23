import QtQuick

Rectangle {
    default property alias content: inner.data
    property int pad: 20
    color: Theme.paper
    radius: 18
    implicitHeight: inner.childrenRect.height + pad * 2
    Item {
        id: inner
        anchors { fill: parent; margins: parent.pad }
    }
}
