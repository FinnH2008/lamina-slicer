#pragma once
#include <QString>
#include <span>

// Werte, die Profis von Hand setzen duerfen.
struct Setting {
    const char *key, *label, *unit, *group;
    double min, max;
    const char *def;     // Vorgabe der Engine, falls das Druckerprofil nichts sagt
    const char *options; // "wert=Name|wert=Name" statt einer Zahl
    const char *help;
};
std::span<const Setting> settings();
const Setting *setting(const QString &key);
