#pragma once
#include "Library.h"

// Was am Drucker angeschraubt ist: Duese und Druckplatte.
struct Hardware {
    double nozzle = .4;      // Durchmesser in mm
    QString tip = "brass";   // brass, hardened oder copper
    QString plate;           // textured, smooth, satin, effect oder cool
    bool operator==(const Hardware &) const = default;
};

namespace Rig {
struct Kind { const char *id, *name, *line; };
const QVector<double> &nozzles();
const QVector<Kind> &tips();
const QVector<Kind> &plates();

Hardware stock(const QString &printerId);
// Unbekanntes und Kaputtes aus den Einstellungen wird durch die Werksausstattung ersetzt.
Hardware checked(const Hardware &h, const QString &printerId);

// Wie viel durch die Oeffnung passt, verglichen mit 0,4 mm Messing.
double flowFactor(const Hardware &h);

// Drucker, dessen Profile, Rezepte und Materialien zur eingebauten Hardware passen.
Library::Printer fit(const Library::Printer &p, const Hardware &h);
}
