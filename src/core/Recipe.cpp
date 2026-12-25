#include "Recipe.h"

#include <QtMath>

namespace {
QString text(double v) { return QString::number(v, 'g', 6); }

QString str(const QJsonValue &v)
{
    return v.isDouble() ? text(v.toDouble()) : v.toString();
}
}

QMap<QString, QString> Recipe::blend(const Library::Printer &p, const RecipeState &s)
{
    QMap<QString, QString> out;
    const double sum = qMax(1e-6, s.speed + s.beauty + s.strength);
    const auto a = p.anchors["speed"].toObject(), b = p.anchors["beauty"].toObject(),
               c = p.anchors["strength"].toObject();
    for (auto it = a.begin(); it != a.end(); ++it) {
        const double v = (it.value().toDouble() * s.speed + b[it.key()].toDouble() * s.beauty
                          + c[it.key()].toDouble() * s.strength) / sum;
        // Zaehlbares ganz, Tempo auf 5, Beschleunigung auf 100 gerundet.
        double r = qRound(v);
        if (it.key().endsWith("_speed"))
            r = qRound(v / 5) * 5;
        else if (it.key().endsWith("_acceleration"))
            r = qRound(v / 100) * 100;
        out[it.key()] = text(r) + (it.key() == "sparse_infill_density" ? "%" : "");
    }
    out["layer_height"] = text(s.layer);
    // Duennere Schichten brauchen mehr Lagen fuer dieselbe geschlossene Decke.
    out["top_shell_thickness"] = "1";
    out["bottom_shell_thickness"] = "0.6";
    out["enable_support"] = s.supports ? "1" : "0";
    if (s.brim) {
        out["brim_type"] = "outer_only";
        out["brim_width"] = "6";
    }
    for (auto it = s.fixed.begin(); it != s.fixed.end(); ++it)
        out[it.key()] = str(it.value());
    for (auto it = s.manual.begin(); it != s.manual.end(); ++it)
        out[it.key()] = it.value();
    // Spiralmodus und Stuetzen schliessen sich in der Engine aus.
    if (out.value("spiral_mode") == "1") {
        out["enable_support"] = "0";
        out["enable_prime_tower"] = "0";
        out["top_shell_thickness"] = "0";
    }
    return out;
}

QJsonObject Recipe::machine(const Library::Printer &p)
{
    return p.machine;
}

int Recipe::flushVolume(const QColor &from, const QColor &to)
{
    // Naeherung aus BambuStudio/OrcaSlicer (FlushVolCalc.cpp, AGPL-3.0).
    if (from == to)
        return 0;
    const auto lum = [](const QColor &c) { return c.redF() * .3 + c.greenF() * .59 + c.blueF() * .11; };
    const auto hs = [](const QColor &c, double *x, double *y) {
        const double h = qMax(0.f, c.hsvHueF()) * 2 * M_PI, r = c.hsvSaturationF() * c.valueF();
        *x = qCos(h) * r;
        *y = qSin(h) * r;
    };
    double ax, ay, bx, by;
    hs(from, &ax, &ay);
    hs(to, &bx, &by);
    double dist = qMin(1.2, std::hypot(ax - bx, ay - by));
    const double lf = lum(from), lt = lum(to);
    double lumi;
    if (lt >= lf) {
        lumi = std::pow(lt - lf, .7) * 560;
    } else {
        lumi = (lf - lt) * 80;
        dist = qMin(.67 * to.valueF() + .33 * from.valueF(), dist);
    }
    const double h = 230 * dist;
    const double v = qMax(60., std::sqrt(h * h + lumi * lumi + h * lumi)); // cos(120°) = -0,5
    return qMin(900, int(v) + 72); // 72 mm3 stehen im Hotend des S1, Obergrenze laut Anycubic 900
}

QJsonObject Recipe::process(const Library::Printer &p, const RecipeState &s, const QVector<Slot> &slots_)
{
    QJsonObject o = p.process;
    const auto v = blend(p, s);
    for (auto it = v.begin(); it != v.end(); ++it)
        if (!it.key().startsWith("lamina_"))
            o[it.key()] = it.value();
    if (v.value("lamina_slopes", "1") == "1" && v.value("spiral_mode") != "1" && s.layer > .075)
        // Bei ganz duennen Schichten bricht die Engine ab, und die Stufen sieht dort ohnehin niemand.
        o["zaa_enabled"] = "1"; // die Duese folgt auf Deckflaechen der echten Form
    o["enable_arc_fitting"] = "0"; // Vorschau und Nachbearbeitung lesen gerade Wege
    QJsonArray matrix;
    for (const auto &a : slots_)
        for (const auto &b : slots_)
            // Die Engine rechnet den Multiplikator ein. Mehr als 900 mm3 laesst Anycubic nicht zu.
            matrix.append(QString::number(&a == &b ? 0 : qMin(flushVolume(a.color, b.color),
                                                             int(900 / qMax(.1, s.flushMultiplier)))));
    o["flush_volumes_matrix"] = matrix;
    o["flush_multiplier"] = QJsonArray{text(s.flushMultiplier)};
    if (slots_.size() < 2)
        o["enable_prime_tower"] = "0";
    return o;
}

QJsonObject Recipe::filament(const Library::Printer &p, const Slot &slot)
{
    const auto m = p.material(slot.materialId);
    auto v = m["values"].toObject();
    for (auto it = slot.tuned.begin(); it != slot.tuned.end(); ++it)
        v[it.key()] = QJsonValue::fromVariant(it.value());
    if (slot.tuned.contains("nozzle")) // Erste Schicht wandert mit der gemessenen Temperatur mit
        v["nozzleFirst"] = qMin(p.info["maxNozzle"].toDouble(), v["nozzle"].toDouble() + 5);

    QJsonObject o = p.bases[m["class"].toString()].toObject();
    const auto set = [&o](const char *key, const QString &value) { o[QLatin1String(key)] = QJsonArray{value}; };
    const auto n = [&v](const char *key) { return text(v[QLatin1String(key)].toDouble()); };
    const auto whole = [&v](const char *key) { return QString::number(qRound(v[QLatin1String(key)].toDouble())); };

    const QString name = m["brand"].toString() + " " + m["name"].toString();
    o["name"] = name;
    set("filament_settings_id", name);
    set("filament_vendor", m["brand"].toString());
    set("filament_type", m["type"].toString());
    set("nozzle_temperature", whole("nozzle"));
    set("nozzle_temperature_initial_layer", whole("nozzleFirst"));
    for (const char *k : {"hot_plate_temp", "hot_plate_temp_initial_layer", "textured_plate_temp",
                          "textured_plate_temp_initial_layer", "cool_plate_temp", "cool_plate_temp_initial_layer",
                          "eng_plate_temp", "eng_plate_temp_initial_layer"})
        set(k, whole("bed"));
    set("filament_max_volumetric_speed", n("maxFlow"));
    set("filament_flow_ratio", n("ratio"));
    set("enable_pressure_advance", "1");
    set("pressure_advance", n("pa"));
    set("fan_min_speed", whole("fanMin"));
    set("fan_max_speed", whole("fanMax"));
    set("slow_down_layer_time", whole("layerTime"));
    set("filament_density", n("density"));
    set("nozzle_temperature_range_low", whole("low"));
    set("nozzle_temperature_range_high", whole("high"));
    if (v["retract"].isDouble())
        set("filament_retraction_length", n("retract"));
    set("filament_colour", slot.color.name().toUpper());
    set("default_filament_colour", slot.color.name().toUpper());
    return o;
}
