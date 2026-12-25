#pragma once
#include "Mesh.h"
#include <QByteArray>
#include <QVector>

// Glattzug: Ist ein Stueck Schraege fertig gedruckt, faehrt die Duese quer ueber die Stufen
// schraeg hinauf und daneben wieder hinunter und druckt eine duenne, schraege
// Haut darueber. Wie viel Material eine Stelle bekommt, folgt aus dem, was dort bis zur glatten
// Flaeche noch fehlt.
//
// Gearbeitet wird in Baendern: Nach jeweils "band" Millimetern Hoehe wird geglaettet, bevor
// weiter gedruckt wird. So steht nie etwas hoeher als "band" ueber der Duesenspitze, und nur
// der Duesenkegel muss gegen das schon Gedruckte geprueft werden.
namespace Glide {
struct Options {
    double layer = .2;      // Schichthoehe, mm
    double flow = 1;        // Faktor auf das Material, das bis zur glatten Flaeche fehlt
    double gain = 4;        // Zuschlag je Steigung (tan)
    double taper = 2.5;      // mm, Auslauf am unteren Strichende
    double skin = 0;      // so dick liegt die schraege Haut ueber der Sollform, mm
    double spacing = .2;    // Abstand der Striche, mm
    double speed = 30;      // mm/s
    double band = 2;        // mm
    QVector<QPair<double, double>> fields; // Testdruck: bis zu diesem x gilt dieser Faktor
    double steepest = 32;   // Grad. Steiler reicht der Duesenkegel nicht hin
    double flat = .45;      // Halbmesser der ebenen Duesenspitze, mm
    double cone = 40;       // Grad, Anstieg des Duesenkegels
    double retract = .8;    // mm
    double liftSpeed = 10;  // mm/s, Z
    double accel = 1500;    // mm/s^2
};
struct Report {
    double area = 0;        // geglaettete Flaeche, mm^2
    double blocked = 0;     // Schraegen, an die die Duese nicht herankam, mm^2
    double seconds = 0;
    double grams = 0;       // bei 1,24 g/cm^3
    int strokes = 0;
};
// meshes liegen schon an ihrem Platz auf der Platte. Ohne passende Schraegen kommt der G-Code unveraendert zurueck.
QByteArray run(const QByteArray &gcode, const QVector<Mesh> &meshes, const Options &o, Report *report = nullptr);
}
