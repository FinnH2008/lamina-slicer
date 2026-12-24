#pragma once
#include "Mesh.h"
#include <functional>

// Bemalung je Dreieck. 0 = Farbe des Teils, n = Spule n.
namespace Paint {
// Teilt jede Kante, fuer die split(a, b) gilt, in der Mitte. Beide Nachbarn sehen dieselbe
// Kante, deshalb entstehen keine Risse. split muss symmetrisch sein.
void refine(Mesh *m, const std::function<bool(const QVector3D &, const QVector3D &)> &split);

// Strich von a nach b. detail = groesste Kantenlaenge unter dem Pinsel.
bool brush(Mesh *m, const QVector3D &a, const QVector3D &b, const QVector3D &normal, float radius, float detail, quint8 value);

// Faerbt die zusammenhaengende Flaeche gleicher Farbe um den Punkt. Knicke ab `angle` Grad halten auf.
bool flood(Mesh *m, const QVector3D &at, const QVector3D &normal, float angle, quint8 value);

// Schreibweise von OrcaSlicer, Bambu Studio und PrusaSlicer.
QByteArray code(quint8 value);
// Haengt die Teildreiecke an. rest = Farbe unbemalter Stellen. Falsch bei kaputten Daten.
bool decode(const QByteArray &code, const QVector3D (&t)[3], quint8 rest, Mesh *out);
void weld(Mesh *m); // schliesst Kanten, an denen nur eine Seite unterteilt ist
}
