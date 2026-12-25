#pragma once
#include "Mesh.h"
#include <QPolygonF>

class QPainterPath;

// Grundkoerper, Schrift und Schnitte.
namespace Shape {
Mesh cylinder(float d, float h);
Mesh cone(float d, float h);
Mesh ball(float d);                       // unten leicht abgeflacht, damit sie haftet
Mesh ring(float outer, float inner, float h);
// Rampen nebeneinander, unten 10, oben 22 Grad. Testkoerper fuer glatte Schraegen.
Mesh ramp(float pitch, int count);
Mesh hook(float size);                    // S-Haken, liegt flach
// Schild mit erhabener Schrift. base = Hoehe der Platte, darueber beginnt die Schrift.
Mesh sign(const QString &text, float letter, float base, float relief, bool loop);

Mesh extrude(const QPainterPath &path, float z0, float z1);
Mesh mirrored(const Mesh &m, int axis);

// Teilt an der Ebene z (nach der Transformation) und schliesst beide Schnittflaechen.
struct Halves { Mesh lower, upper; };
Halves cut(const Mesh &m, const QMatrix4x4 &t, float z);

// Dreiecke fuer geschlossene Konturen, gerade-ungerade gefuellt. Gegen den Uhrzeigersinn.
QVector<QPointF> triangulate(const QVector<QPolygonF> &contours);
}
