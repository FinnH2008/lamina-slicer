#pragma once
#include <QByteArray>
#include <QColor>
#include <QString>
#include <QVector>
#include <QVector3D>

// Extrudierte Strecke fuer die Vorschau.
struct Segment {
    QVector3D a, b;
    float width, height, feed; // mm, mm, mm/s
    quint16 layer;
    quint8 role, slot;
};

struct GCodeDoc {
    enum Role : quint8 { OuterWall, InnerWall, Sparse, Solid, Top, Bottom, Bridge, Support, Tower, Ironed, Other, RoleCount };

    QVector<Segment> segments;
    QVector<int> layerStart; // erster Segmentindex je Schicht
    QVector<float> layerZ;
    float maxFeed = 1;

    int layers() const { return int(layerZ.size()); }
    static GCodeDoc parse(const QByteArray &data);
};

struct SliceStats {
    double seconds = 0, grams = 0, meters = 0;
    int changes = 0;
    QVector<double> gramsPer; // je Spule
    static SliceStats parse(const QByteArray &data);
};

namespace PostProcess {
// Haelt vor einer Schicht an. color: Filament wechseln statt nur pausieren.
struct Pause { double z; bool color; };
QByteArray withPauses(const QByteArray &in, const QString &printerId, const QVector<Pause> &pauses);

struct Tower {            // Kalibrierturm: Wert steigt stufenweise mit der Hoehe
    QString kind;         // "", "pa", "temp" oder "skin"
    double start = 0, step = 0, band = 5; // band = mm je Stufe
};
// Zaehlt Sekunden zu allen Zeitangaben im Kopf und Fuss dazu.
void addTime(QByteArray *gcode, double seconds);
// Korrigiert druckerspezifische Fehler der Engine und setzt Vorschaubilder ein.
QByteArray run(const QByteArray &in, const QString &printerId, const Tower &tower,
               const QVector<QByteArray> &pngs, const QVector<QSize> &sizes);
}
