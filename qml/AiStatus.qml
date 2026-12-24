import QtQuick
import Lamina

// Zustand der KI: laden, anhalten, entfernen.
Column {
    id: root
    property color tone: Theme.ink
    readonly property var guide: App.guide
    readonly property bool loading: guide.aiState === "loading"
    spacing: 8
    Label {
        width: parent.width; color: root.tone
        text: root.loading ? (root.guide.aiProgress >= 0.999 ? "KI wird geprüft" : "KI wird geladen: " + Theme.de(root.guide.aiProgress * root.guide.gigabytes, 1) + " von " + Theme.de(root.guide.gigabytes, 1) + " GB")
            : root.guide.aiState === "ready" ? "Die KI ist bereit und läuft nur auf diesem PC."
            : root.guide.aiProgress > 0 ? "Der Download ist angehalten." : "Mit der KI erkennt Lamina dein Teil am Bild und versteht deinen Wunsch besser."
    }
    Item {
        visible: root.loading; width: parent.width; height: 12
        Rectangle { width: parent.width; height: 4; y: 4; radius: 2; color: root.tone; opacity: 0.25 }
        Rectangle { width: Math.max(12, parent.width * root.guide.aiProgress); height: 12; radius: 6; color: App.slotList[0].color; border { width: 2; color: root.tone } Behavior on width { NumberAnimation { duration: Theme.ms(300) } } }
    }
    Pill {
        visible: root.guide.possible
        fill: root.tone; outline: true
        text: root.loading ? "Anhalten" : root.guide.aiState === "ready" ? "KI entfernen" : root.guide.aiProgress > 0 ? "Weiterladen" : "KI dazuholen, " + Theme.de(root.guide.gigabytes, 1) + " GB"
        onClicked: root.loading ? root.guide.pauseAi() : root.guide.aiState === "ready" ? root.guide.removeAi() : root.guide.installAi()
    }
}
