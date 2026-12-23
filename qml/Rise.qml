import QtQuick

// Gestaffelter Auftritt: schiebt den Inhalt federnd an seinen Platz.
Translate {
    id: root
    property int order: 0
    property real from: 46
    function play() { if (App.calm) return; anim.stop(); y = from; anim.start() }
    property Animation anim: SequentialAnimation {
        PauseAnimation { duration: 60 + root.order * 55 }
        SpringAnimation { target: root; property: "y"; to: 0; spring: 3.6; damping: 0.26; epsilon: 0.2 }
    }
}
