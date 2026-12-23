pragma Singleton
import QtQuick
import Lamina

QtObject {
    readonly property color ink: "#17191F"
    readonly property color soft: "#5B606B"
    readonly property color line: "#D9DCE1"
    readonly property color wash: "#F1F3F5"
    readonly property color paper: "#FFFFFF"
    readonly property color good: "#12805C"
    readonly property color bad: "#C22F1E"

    readonly property string display: "Bricolage Grotesque"
    readonly property string body: "Atkinson Hyperlegible Next"

    // Jede Seite hat ihre eigene Farbwelt.
    readonly property var pages: ({
        start:       { color: "#FFC83D", on: "#17191F" },
        platte:      { color: "#2A49D4", on: "#FFFFFF" },
        material:    { color: "#DDE6E1", on: "#17191F" },
        rezept:      { color: "#FF7153", on: "#17191F" },
        vorschau:    { color: "#20182D", on: "#FFFFFF" },
        drucken:     { color: "#0F7F5F", on: "#FFFFFF" },
        feinschliff: { color: "#BCDFF3", on: "#17191F" },
        doktor:      { color: "#F6A9C0", on: "#17191F" },
        werkstatt:   { color: "#D9C39A", on: "#17191F" }
    })

    function ms(t: real): int { return App.calm ? 0 : t }
    function contrast(c: color): color {
        return c.r * 0.3 + c.g * 0.59 + c.b * 0.11 > 0.55 ? ink : paper
    }
    function duration(s: real): string {
        const m = Math.round(s / 60)
        return m < 60 ? m + " min" : Math.floor(m / 60) + " h " + (m % 60 < 10 ? "0" : "") + m % 60 + " min"
    }
    function de(v: real, digits: int): string { return v.toFixed(digits).replace(".", ",") }
}
