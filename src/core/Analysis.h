#pragma once
#include "Mesh.h"
#include <QQuaternion>

// Schaut sich ein Teil so an, wie es auf der Platte liegt.
struct Analysis {
    double overhang = 0;  // mm2 steiler als 45 Grad, die frei in der Luft haengen
    double contact = 0;   // mm2 Auflage
    double volume = 0;    // mm3
    double height = 0;
    int openEdges = 0;    // Kanten, an denen das Netz nicht geschlossen ist

    static Analysis of(const Mesh &m, const QMatrix4x4 &rotScale);
    // Typische duennste Wand in mm, 0 wenn nichts Duennes gefunden wurde.
    static double thinnest(const Mesh &m, const QMatrix4x4 &t);
    // Schichthoehen als Paare aus z und Hoehe: duenn, wo Stufen auffallen, sonst voll.
    // Flacher als easy (Grad) kuemmern sich andere Verfahren um die Stufen. Leer, wenn sich nichts lohnt.
    static QVector<double> layerHeights(const Mesh &m, double first, double layer, double least, double easy);
    // Lage mit wenig Ueberhang, guter Auflage und geringer Hoehe.
    static QQuaternion bestPose(const Mesh &m);
};
