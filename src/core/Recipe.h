#pragma once
#include "Library.h"
#include <QColor>
#include <QMap>
#include <QVariantMap>

// Ein eingelegtes Filament.
struct Slot {
    QString materialId;
    QColor color;
    QVariantMap tuned; // selbst gemessene Werte: nozzle, ratio, pa, maxFlow, skin
};

// Was gedruckt werden soll, in Worten der App.
struct RecipeState {
    double speed = .4, beauty = .4, strength = .2;
    double layer = .2;
    QJsonObject fixed;            // feste Werte des gewaehlten Rezepts
    QMap<QString, QString> manual; // vom Profi gesetzte Werte, gewinnen immer
    bool supports = false;
    bool brim = false;
    double flushMultiplier = 1.0;
};

namespace Recipe {
// Mischt die drei Eckpunkte und legt feste und manuelle Werte darueber.
QMap<QString, QString> blend(const Library::Printer &p, const RecipeState &s);

QJsonObject machine(const Library::Printer &p);
QJsonObject process(const Library::Printer &p, const RecipeState &s, const QVector<Slot> &slots_);
QJsonObject filament(const Library::Printer &p, const Slot &slot);

// Spuelvolumen in mm3 zwischen zwei Farben.
int flushVolume(const QColor &from, const QColor &to);
}
