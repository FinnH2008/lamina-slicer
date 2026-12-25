import QtQuick
import QtQuick.Templates as T
import Lamina

// Einrichtung beim ersten Start. Mit jeder Antwort waechst rechts ein Druck weiter.
Item {
    id: page
    property int step: 0
    property int next: 0
    readonly property bool low: height < 700
    readonly property int last: 6
    readonly property var moods: ["start", "rezept", "werkstatt", "material", "feinschliff", "vorschau", "start"]
    readonly property color tone: Theme.pages[moods[step]].on
    readonly property var guide: App.guide
    readonly property var mat: App.slotList[0]
    property var win: Window.window
    readonly property var titles: ["Hallo,\nich bin Lamina", "Welcher\nDrucker?", "Was ist\nmontiert?", "Was ist\neingelegt?", "Wie viel willst\ndu sehen?", "Soll ich\nmitdenken?", "Fertig\neingerichtet"]
    readonly property var lines: [
        "Dein Slicer für den Kobra S1 und den MINI+. Ein paar Fragen, dann kennt Lamina deine Werkstatt.",
        "Bett, Tempo und alle Profile richten sich danach. Du kannst jederzeit wechseln.",
        "Düse und Platte ab Werk sind schon gewählt. Hast du etwas getauscht, stell es hier um.",
        "Filament und Farbe reichen. Temperaturen und Fluss bringt Lamina mit.",
        "Beides druckt gleich gut. Umschalten geht später oben rechts.",
        "Eine kleine KI sieht sich dein Modell von allen Seiten an, liest, was du damit vorhast, und Lamina stellt danach die Druckwerte ein.",
        "Der Turm ist komplett und du bist startklar. Klick ihn ruhig mal an."]
    function enter() { go(0) }
    function go(n) {
        next = Math.max(0, Math.min(last, n))
        win.setMood(moods[next])
        if (App.calm || next === step) { step = next; land() } else turn.restart()
    }
    function land() { for (const r of [r0, r1, r2]) r.play() }
    // Erst faerbt sich die Seite um, dann kommt die neue Frage.
    SequentialAnimation {
        id: turn
        NumberAnimation { targets: [left, bar]; property: "opacity"; to: 0; duration: 130 }
        PauseAnimation { duration: 230 }
        ScriptAction { script: { page.step = page.next; page.land() } }
        NumberAnimation { targets: [left, bar]; property: "opacity"; to: 1; duration: 180 }
    }
    function leave(to) { App.welcomed = true; win.go(to) }
    function filament(brand, type) {
        const of = App.materials.filter(m => m.level !== "no" && m.brand === brand)
        const hit = of.filter(m => m.type === type).sort((a, b) => a.name.length - b.name.length)
        if (hit.length) App.setSlotMaterial(0, hit[0].id)
        return hit.length > 0
    }

    component Chip: Pill { property bool on: false; fill: page.tone; outline: !on; Accessible.checked: on }

    Column {
        id: left
        x: 72; y: Math.max(-56, Math.min((parent.height - 90 - height) * 0.42, parent.height - 104 - height)) // darf in die leere Kopfzeile ragen
        width: Math.min(660, parent.width * 0.54)
        spacing: page.low ? 12 : 20
        LayerText { text: page.titles[page.step]; color: page.tone; size: Math.min(84, page.width * 0.062, page.height * 0.105); slices: 12; transform: Rise { id: r0; order: 0 } }
        Label { width: Math.min(560, parent.width); color: page.tone; font.pixelSize: 20; text: page.lines[page.step]; transform: Rise { id: r1; order: 1 } }

        Item {
            width: parent.width; height: childrenRect.height
            transform: Rise { id: r2; order: 2; from: 80 }

            // Drucker
            Row {
                visible: page.step === 1; spacing: 20; topPadding: 14
                Repeater {
                    model: App.printers
                    T.Button {
                        id: machine
                        required property var modelData
                        readonly property bool on: App.printer.id === modelData.id
                        width: 230; height: 276; y: on ? 0 : 14
                        Accessible.name: modelData.name; Accessible.checked: on
                        onClicked: App.setPrinter(modelData.id)
                        Behavior on y { enabled: !App.calm; SpringAnimation { spring: 3.5; damping: 0.2 } }
                        background: Rectangle { radius: 26; color: machine.on ? Theme.ink : "transparent"; border { width: 3; color: Theme.ink } Behavior on color { ColorAnimation { duration: Theme.ms(220) } } Rectangle { anchors { fill: parent; margins: -6 } radius: 31; color: "transparent"; border { width: 2; color: Theme.ink } visible: machine.visualFocus } }
                        contentItem: Item {
                            PrinterFigure { anchors.horizontalCenter: parent.horizontalCenter; y: 20; width: 160; kinematics: machine.modelData.kinematics; running: machine.on || machine.hovered; line: machine.on && kinematics !== "corexy" ? "#F4F6F8" : Theme.ink; filament: page.mat.color }
                            Text { x: 20; y: 200; width: 190; wrapMode: Text.WordWrap; lineHeight: 0.95; text: machine.modelData.name; color: machine.on ? "white" : Theme.ink; font { family: Theme.display; pixelSize: 23; weight: 700 } }
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }
            // Duese und Platte
            HardwarePicker { visible: page.step === 2; width: parent.width; tight: page.height < 760; tone: page.tone }
            // Filament
            Column {
                visible: page.step === 3; spacing: page.low ? 8 : 14; width: parent.width
                Label { strong: true; text: "Marke" }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater {
                        model: ["Anycubic", "Bambu Lab", "Prusament", "eSUN", "SUNLU", "Polymaker", "Elegoo", "Overture", "Generic"].filter(b => App.materials.some(m => m.brand === b))
                        Chip { required property string modelData; text: modelData === "Generic" ? "Andere" : modelData; on: page.mat.brand === modelData; onClicked: if (!page.filament(modelData, page.mat.type)) page.filament(modelData, "PLA") || page.filament(modelData, "PETG") }
                    }
                }
                Label { strong: true; text: "Sorte" }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater {
                        model: ["PLA", "PETG", "TPU", "ASA", "ABS"].filter(t => App.materials.some(m => m.brand === page.mat.brand && m.type === t && m.level !== "no"))
                        Chip { required property string modelData; text: modelData; on: page.mat.type === modelData; onClicked: page.filament(page.mat.brand, modelData) }
                    }
                }
                Label { strong: true; text: "Farbe" }
                Row {
                    spacing: 10
                    Repeater {
                        model: [["Türkis", "#2EC4D6"], ["Blau", "#2456E6"], ["Rot", "#E2382F"], ["Orange", "#FF7F2A"], ["Gelb", "#FFC83D"], ["Grün", "#2FA35B"], ["Rosa", "#F48FB1"], ["Weiß", "#F4F4F0"], ["Grau", "#8E949E"], ["Schwarz", "#22252B"]]
                        T.Button {
                            id: dot
                            required property var modelData
                            readonly property bool on: Qt.colorEqual(page.mat.color, modelData[1])
                            width: 42; height: 42; Accessible.name: modelData[0]; Accessible.checked: on
                            onClicked: App.setSlotColor(0, modelData[1])
                            background: Rectangle { radius: 21; color: dot.modelData[1]; border { width: dot.on || dot.visualFocus ? 4 : 1; color: Theme.ink } }
                            scale: on ? 1.16 : hovered ? 1.08 : 1
                            Behavior on scale { enabled: !App.calm; SpringAnimation { spring: 5; damping: 0.2 } }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                }
                Label { text: "Eingestellt: " + page.mat.brand + " " + page.mat.name + (App.printer.slots > 1 ? ". Weitere Spulen legst du auf der Materialseite ein." : "") }
            }
            // Umfang
            Column {
                visible: page.step === 4; spacing: 22
                Row {
                    spacing: 20
                    Repeater {
                        model: [[false, "Das Wichtige", "Rezept wählen, drucken. Lamina kümmert sich um den Rest."], [true, "Alles", "Dazu 45 Werte zum Selberdrehen, von der Naht bis zur Beschleunigung."]]
                        T.Button {
                            id: mode
                            required property var modelData
                            readonly property bool on: App.expert === modelData[0]
                            width: 270; height: 210; Accessible.name: modelData[1] + ". " + modelData[2]; Accessible.checked: on
                            onClicked: App.expert = modelData[0]
                            background: Rectangle { radius: 26; color: mode.on ? Theme.ink : "transparent"; border { width: 3; color: Theme.ink } Behavior on color { ColorAnimation { duration: Theme.ms(220) } } Rectangle { anchors { fill: parent; margins: -6 } radius: 31; color: "transparent"; border { width: 2; color: Theme.ink } visible: mode.visualFocus } }
                            contentItem: Item {
                                Row { // ein Regler oder viele
                                    x: 24; y: 26; spacing: mode.modelData[0] ? 9 : 0
                                    Repeater {
                                        model: mode.modelData[0] ? 9 : 1
                                        Item {
                                            id: slider
                                            required property int index
                                            width: mode.modelData[0] ? 15 : 60; height: 56
                                            property real v: 0.5 + 0.4 * Math.sin(index * 2.1 + (mode.on ? 2.4 : 0))
                                            Behavior on v { enabled: !App.calm; SpringAnimation { spring: 2.6; damping: 0.16; epsilon: 0.002 } }
                                            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: 4; height: 56; radius: 2; color: mode.on ? "#5A6070" : "#7A8FA0" }
                                            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: slider.v * 42; width: parent.width; height: 14; radius: 7; color: mode.on ? page.mat.color : Theme.ink }
                                        }
                                    }
                                }
                                Text { x: 24; y: 98; text: mode.modelData[1]; color: mode.on ? "white" : Theme.ink; font { family: Theme.display; pixelSize: 26; weight: 700 } }
                                Label { x: 24; y: 132; width: 222; color: mode.on ? "white" : Theme.ink; text: mode.modelData[2] }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                }
                Toggle { text: "Ruhige Oberfläche ohne Animationen"; checked: App.calm; onToggled: App.calm = checked }
            }
            // KI
            Column {
                visible: page.step === 5; spacing: page.low ? 10 : 16; width: Math.min(580, parent.width)
                Repeater {
                    model: ["Sie läuft auf deinem PC. Deine Modelle verlassen ihn nicht, ein Konto brauchst du nicht.",
                            "Einmal " + Theme.de(page.guide.gigabytes, 1) + " GB laden, im Hintergrund. Du kannst sofort loslegen und sie später wieder löschen.",
                            "Es geht auch ohne. Dann richtet sich Lamina nach Form, Dateiname und Stichworten."]
                    Row {
                        required property string modelData
                        required property int index
                        spacing: 14
                        Rectangle { y: 7; width: 26 + index * 8; height: 9; radius: 5; color: page.mat.color }
                        Label { width: 500; color: "white"; font.pixelSize: 17; text: modelData }
                    }
                }
                Label {
                    visible: !page.guide.possible || !page.guide.roomy; width: parent.width; color: "#FFC83D"; strong: true
                    text: !page.guide.possible ? "Die KI gibt es vorerst nur in der Windows-Version." : "Dein PC hat " + Math.round(page.guide.memory) + " GB Arbeitsspeicher. Die KI braucht mindestens 8, ich rate dir hier davon ab."
                }
            }
            // Los geht's
            Column {
                visible: page.step === 6; spacing: 22
                Row {
                    spacing: 14
                    Pill { big: true; text: "Modell öffnen"; onClicked: page.win.pick() }
                    Pill { big: true; outline: true; text: "Beispiel laden"; onClicked: App.openSample() }
                    Pill { big: true; outline: true; text: "Erst umsehen"; onClicked: page.leave("start") }
                }
                AiStatus { visible: page.guide.aiState !== "none"; width: 460 }
            }
        }
    }

    GrowingPrint {
        anchors { right: parent.right; rightMargin: page.width * 0.05; bottom: parent.bottom; bottomMargin: 74 }
        width: page.width * 0.33; height: page.height * 0.84
        goal: (page.next + 1) / (page.last + 1)
        filament: page.mat.color
        tone: page.tone
        scan: page.step === 5
        done: page.step === 6
    }

    Item {
        id: bar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 30; leftMargin: 72; rightMargin: 72 }
        height: 58
        Pill { visible: page.step > 0; anchors.verticalCenter: parent.verticalCenter; fill: page.tone; outline: true; text: "Zurück"; onClicked: page.go(page.next - 1) }
        Row { // Fortschritt als Strang
            x: 120; anchors.verticalCenter: parent.verticalCenter; spacing: 6; visible: page.step > 0
            Repeater {
                model: page.last + 1
                Rectangle {
                    required property int index
                    width: index === page.step ? 44 : 14; height: 10; radius: 5; color: page.tone; opacity: index <= page.step ? 1 : 0.3
                    Behavior on width { enabled: !App.calm; SpringAnimation { spring: 4; damping: 0.24 } }
                }
            }
        }
        Pill { visible: page.step < 5; x: page.step > 0 ? 330 : 0; big: true; fill: page.tone; text: page.step === 0 ? "Los geht’s" : "Weiter"; onClicked: page.go(page.next + 1) }
        Row {
            visible: page.step === 5; x: 330; spacing: 14
            Pill { big: true; fill: "#FFC83D"; visible: page.guide.aiState === "none" && page.guide.possible; text: "Ja, KI dazuholen"; onClicked: { page.guide.installAi(); if (page.guide.aiState !== "none") page.go(6) } }
            Pill { big: true; fill: "white"; outline: true; text: page.guide.aiState === "none" ? "Erst mal ohne" : "Weiter"; onClicked: page.go(6) }
        }
        Pill { visible: page.step === 0; x: 190; anchors.verticalCenter: parent.verticalCenter; fill: page.tone; outline: true; text: "Überspringen"; onClicked: page.leave("start") }
    }
}
