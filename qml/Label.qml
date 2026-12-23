import QtQuick

Text {
    property bool strong: false
    color: Theme.ink
    wrapMode: Text.WordWrap
    lineHeight: 1.15
    font { family: Theme.body; pixelSize: 15; weight: strong ? 700 : 400 }
}
