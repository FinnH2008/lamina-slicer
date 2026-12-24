#pragma once
#include "Analysis.h"
#include "Recipe.h"
#include <QImage>
#include <optional>

// Uebersetzt "Was ist das und was soll es aushalten?" in Druckwerte.
// Gedeutet wird von der KI oder nach festen Regeln, gerechnet wird immer hier.
struct Insight {
    QString kind = "other"; // siehe Advisor::kinds()
    QString name;           // nur von der KI, z. B. "Regalhalter"
    int load = 0;           // 0 = nur ansehen, 1 = Alltag, 2 = schwer
    bool fine = false, fit = false, hot = false, bendy = false;
    QString priority = "balanced"; // balanced, speed, beauty, strength, quiet
    bool ai = false;
};

struct Facts {
    Analysis shape;
    QVector3D size;
    double thin = 0;          // duennste Wand in mm, 0 = unbekannt
    double poseOverhang = -1; // Ueberhang in der besten Lage, -1 = nicht geprueft
};

struct Advice {
    struct Reason { QString title, why; };
    QString recipe;
    double layer = .2;
    bool supports = false, brim = false, turn = false;
    QMap<QString, QString> params;
    QVector<Reason> reasons;
    QString materialId; // Filament, das besser passen wuerde
    QString materialWhy;
};

namespace Advisor {
struct Kind { const char *id, *name; };
const QVector<Kind> &kinds();

// Ohne KI: Dateiname, Form und Stichworte im Wunsch.
Insight guess(const QString &file, const QString &wish, const Facts &f);
Advice advise(const Insight &in, const Facts &f, const Library::Printer &p, const Slot &slot);

QByteArray question(const QImage &sheet, const QString &file, const QString &wish, const Facts &f);
std::optional<Insight> answer(const QByteArray &reply, const QString &wish);
}
