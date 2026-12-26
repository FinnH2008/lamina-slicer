#pragma once
#include "Rig.h"
#include <QByteArray>
#include <QJsonObject>
#include <QVector>

// Rechenkern: rechnet fuer jede Schicht aus, wie heiss die Duese sein muss, wie viel Luft das Teil
// braucht und ob die Schicht langsamer werden muss, und schreibt das in den G-Code.
//
// Zwei Modelle:
// 1. Schmelzen: Filament in einem beheizten Kanal (Graetz-Loesung fuer konstante Wandtemperatur).
//    Je schneller es durchlaeuft, desto kaelter ist sein Kern beim Austritt.
// 2. Abkuehlen: ein Stapel Schichten, eindimensional und implizit gerechnet. Waerme geht nach unten
//    ins Teil und ins Bett, nach oben und zur Seite in die Luft. Gesucht ist die Temperatur der
//    letzten Schicht in dem Moment, in dem die Duese wiederkommt.
namespace Thermo {
struct Stuff {               // Material, SI ausser Temperaturen in Grad Celsius
    double nozzle = 215, first = 220, low = 190, high = 240, bed = 60;
    double maxFlow = 12;     // mm3/s
    double fanMin = 100, fanMax = 100; // Prozent
    int fanOff = 1;          // so viele Schichten bleibt der Luefter aus
    double density = 1240, heat = 1800, conduct = .16; // kg/m3, J/kgK, W/mK
    double firm = 65;        // so kalt soll eine Schicht sein, bevor die naechste kommt
};
struct Options {
    Stuff stuff;
    double hottest = 300;    // Grenze des Druckers
    bool enclosed = false;
    double accel = 3000;     // bis der G-Code etwas anderes sagt
    double slowest = 15;     // mm/s, langsamer wird zum Kuehlen nicht gedruckt
    bool heatLive = true;    // Duesentemperatur waehrend des Drucks anpassen
};
struct Layer {
    double z = 0, height = .2;
    double seconds = 0;      // Dauer nach der Anpassung
    double flow = 0;         // mm3/s
    double nozzle = 0, fan = 0;
    double surface = 0;      // Grad, wenn die naechste Schicht kommt
    double slowed = 1;       // Tempofaktor, 1 = unveraendert
};
struct Report {
    QVector<Layer> layers;
    double added = 0;        // Sekunden zum Kuehlen
    double coolest = 0, hottest = 0; // Duese, ohne erste Schicht
    double firm = 0;         // Ziel fuer die Oberflaeche
    int soft = 0;            // Schichten, die trotz allem zu warm bleiben
};

Stuff stuffOf(const QJsonObject &material, const QJsonObject &base);
// Wie viel Waerme dem Strang beim Austritt fehlt (0 = ganz auf Duesentemperatur).
double unmelted(const Stuff &s, double flow);
// Duesentemperatur, bei der der Strang so warm austritt wie beim Profilwert und ueblichem Tempo.
double nozzleFor(const Options &o, double flow);

QByteArray run(const QByteArray &gcode, const Options &o, Report *report = nullptr);
}
