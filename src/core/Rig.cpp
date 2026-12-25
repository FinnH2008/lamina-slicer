#include "Rig.h"

#include <QRegularExpression>
#include <QSet>
#include <QtMath>

namespace {
constexpr double Base = .4; // dafuer sind die Profile gemacht

QString text(double v) { return QString::number(v, 'g', 6); }
double round2(double v) { return qRound(v * 100) / 100.; }

// Mehr Waende bei feiner Duese, weniger bei grosser: die Wand bleibt etwa gleich dick.
int walls(double n, double d)
{
    if (n <= 1)
        return int(n);
    const double k = n * Base / d;
    return d < Base ? qMin(int(std::ceil(k - .01)), int(n) * 3) : qMax(2, qRound(k));
}

int shells(double n, double d)
{
    return n <= 0 || d <= Base ? int(n) : qMax(3, qRound(n * Base / d));
}

// Der MINI+ zieht vor dem Druck eine Linie mit fester Menge. Durch eine feine Duese passt die nicht.
QString introLine(const QString &gcode, double d)
{
    if (d >= Base)
        return gcode;
    static const QRegularExpression move(R"(^(G1 X[\d.]+) E([\d.]+) F([\d.]+)$)", QRegularExpression::MultilineOption);
    const double less = std::pow(d / Base, 2), slow = qMin(1., std::pow(d / Base, 4) * 2.5 / less);
    QString out;
    qsizetype at = 0;
    for (auto it = move.globalMatch(gcode); it.hasNext();) {
        const auto m = it.next();
        out += gcode.mid(at, m.capturedStart() - at) + m.captured(1) + " E" + QString::number(m.captured(2).toDouble() * less, 'f', 3) + " F"
            + QString::number(qMax(30., m.captured(3).toDouble() * slow), 'f', 0);
        at = m.capturedEnd();
    }
    return out + gcode.mid(at);
}
}

const QVector<double> &Rig::nozzles()
{
    static const QVector<double> l{.1, .2, .25, .4, .6, .8, 1.0, 1.2};
    return l;
}

const QVector<Rig::Kind> &Rig::tips()
{
    static const QVector<Kind> l{
        {"brass", "Messing", "Leitet Wärme gut. Der Standard für alles ohne Fasern."},
        {"hardened", "Gehärteter Stahl", "Hält Fasern und Leuchtpigmente aus. Leitet schlechter, deshalb druckt Lamina 5 °C heißer und etwas langsamer."},
        {"copper", "Kupfer, beschichtet", "Leitet am besten und hält die Temperatur ruhiger. Für Fasern zu weich."}};
    return l;
}

const QVector<Rig::Kind> &Rig::plates()
{
    static const QVector<Kind> l{
        {"textured", "Texturiertes PEI", "Raue Unterseite, Teile lösen sich nach dem Abkühlen fast von selbst."},
        {"smooth", "Glattes PEI", "Glänzende Unterseite und sehr starke Haftung."},
        {"satin", "Satiniertes PEI", "Fein mattierte Unterseite, passt zu fast allem."},
        {"effect", "Effektplatte", "Prägt ihr Muster in die Unterseite, etwa Carbon oder Hologramm."},
        {"cool", "Kühle Griffplatte", "Hält PLA schon bei 45 °C, zum Beispiel SuperTack oder CryoGrip."}};
    return l;
}

Hardware Rig::stock(const QString &id)
{
    return {Base, "brass", id == "prusa-mini" ? "smooth" : "textured"};
}

Hardware Rig::checked(const Hardware &h, const QString &id)
{
    auto r = stock(id);
    for (const double d : nozzles())
        if (qAbs(d - h.nozzle) < 1e-3)
            r.nozzle = d;
    for (const auto &k : tips())
        if (h.tip == k.id)
            r.tip = k.id;
    for (const auto &k : plates())
        if (h.plate == k.id)
            r.plate = k.id;
    return r;
}

double Rig::flowFactor(const Hardware &h)
{
    // Unter 0,4 mm begrenzt der Druck in der Oeffnung, darueber das Aufschmelzen.
    // Anycubic (S1 Max, PLA): 0,25 mm 2 mm3/s, 0,4 bis 0,8 mm 12 bis 15 mm3/s. (0,25 / 0,4)^4 trifft das.
    const double bore = qMin(1., std::pow(h.nozzle / Base, 4));
    return bore * (h.tip == "hardened" ? .9 : 1.);
}

Library::Printer Rig::fit(const Library::Printer &p, const Hardware &h)
{
    auto r = p;
    const double d = h.nozzle, k = d / Base;
    const bool other = qAbs(d - Base) > 1e-3;

    r.info["nozzle"] = d;
    if (other) {
        // Schichten von 20 bis 70 % der Duese, so stuft auch Anycubic ab.
        QJsonArray layers;
        for (const double part : {.2, .3, .4, .5, .6, .7}) {
            const double l = round2(d * part);
            if (l >= .039 && (layers.isEmpty() || l > layers.last().toDouble() + .001))
                layers.append(l);
        }
        r.info["layers"] = layers;
        const double least = layers.first().toDouble(), most = layers.last().toDouble();

        r.machine["nozzle_diameter"] = QJsonArray{text(d)};
        r.machine["printer_variant"] = text(d);
        r.machine["min_layer_height"] = QJsonArray{text(least)};
        r.machine["max_layer_height"] = QJsonArray{text(most)};
        r.machine["machine_start_gcode"] = introLine(p.machine["machine_start_gcode"].toString(), d);

        for (auto it = r.process.begin(); it != r.process.end(); ++it) {
            if (!it.key().endsWith("line_width"))
                continue;
            const double w = it.value().toString().toDouble();
            if (w > 0) // Hersteller zaehlen den Unterschied dazu: 0,42 wird bei 0,6 zu 0,62
                it.value() = text(round2(qMin(w + d - Base, d * 1.4)));
        }
        r.process["layer_height"] = text(round2(d / 2));
        r.process["initial_layer_print_height"] = text(d < .15 ? .06 : d < Base ? round2(d * .6) : qMin(.5, d / 2));
        r.process["wall_loops"] = QString::number(walls(p.process["wall_loops"].toString().toDouble(), d));
        for (const char *key : {"support_top_z_distance", "support_bottom_z_distance"})
            r.process[QLatin1String(key)] = text(round2(p.process[QLatin1String(key)].toString().toDouble() * qBound(.3, k, 1.6)));

        for (const char *corner : {"speed", "beauty", "strength"}) {
            auto a = r.anchors[QLatin1String(corner)].toObject();
            a["wall_loops"] = walls(a["wall_loops"].toDouble(), d);
            for (const char *key : {"top_shell_layers", "bottom_shell_layers"})
                a[QLatin1String(key)] = shells(a[QLatin1String(key)].toDouble(), d);
            r.anchors[QLatin1String(corner)] = a;
        }
        for (auto v : r.recipes) {
            auto o = v.toObject();
            double best = layers.first().toDouble();
            for (const auto &l : std::as_const(layers))
                if (qAbs(l.toDouble() - o["layer"].toDouble() * k) < qAbs(best - o["layer"].toDouble() * k) - 1e-6)
                    best = l.toDouble();
            o["layer"] = best;
            auto f = o["fixed"].toObject();
            if (f.contains("wall_loops"))
                f["wall_loops"] = QString::number(walls(f["wall_loops"].toString().toDouble(), d));
            o["fixed"] = f;
            v = o;
        }
    }
    r.machine["nozzle_type"] = h.tip == "hardened" ? "hardened_steel" : "brass"; // Kupfer kennt die Engine nicht

    // Warnungen, die nur an Material und Drucker haengen, stufen ein Material auf "care". Reine Tipps stehen auch bei "ok".
    QSet<QString> tips;
    for (const auto &m : p.materials)
        if (m.toObject()["level"] == "ok")
            for (const auto &n : m.toObject()["notes"].toArray())
                tips << n.toString();

    const double hot = p.info["maxNozzle"].toDouble();
    for (auto v : r.materials) {
        auto m = v.toObject();
        auto val = m["values"].toObject();
        const QString type = m["class"].toString();
        const auto is = [&](const char *t) { return type.startsWith(QLatin1String(t)); };
        QStringList notes;
        bool no = m["level"] == "no", care = false;
        const bool fibre = val["hrc"].toDouble() >= 30;
        for (const auto &n : m["notes"].toArray()) {
            const auto s = n.toString();
            if (s.startsWith("Abrasiv"))
                continue;
            notes << s;
            care = care || !tips.contains(s);
        }
        const auto warn = [&](const QString &s, bool stop = false) {
            notes.prepend(s);
            care = true;
            if (stop) {
                no = true;
                m["blocked"] = s;
            }
        };
        val["maxFlow"] = qMax(.03, qRound(val["maxFlow"].toDouble() * flowFactor(h) * 1000) / 1000.);
        if (h.tip == "hardened")
            for (const char *key : {"nozzle", "nozzleFirst"})
                val[QLatin1String(key)] = qMax(val[QLatin1String(key)].toDouble(), qMin(hot, val[QLatin1String(key)].toDouble() + 5));
        if (fibre && d < Base)
            warn(QStringLiteral("Fasern und grobe Pigmente verstopfen eine Düse unter 0,4 mm."), true);
        else if (fibre && h.tip != "hardened")
            warn(QStringLiteral("Abrasiv: Schleift deine Düse ab. Nimm gehärteten Stahl."));

        const double bed = val["bed"].toDouble();
        if (h.plate == "smooth" && (is("PETG") || is("TPU") || is("PC") || is("PA")))
            warn(QStringLiteral("Verbindet sich sehr fest mit glattem PEI. Trag vorher dünn Klebestift auf, er wirkt als Trennmittel."));
        if (h.plate == "effect") {
            if (bed > 85)
                warn(QStringLiteral("Braucht %1 °C am Bett. Effektfolien vertragen meist nur 80 °C.").arg(bed), true);
            else
                val["bed"] = qMin(bed, 80.);
        }
        if (h.plate == "cool") { // Bettwerte laut Bambu fuer SuperTack
            if (is("PLA"))
                val["bed"] = qMin(bed, is("PLA-CF") ? 50. : 45.);
            else if (is("PETG"))
                val["bed"] = qMin(bed, 70.);
            else
                warn(QStringLiteral("Für kühle Griffplatten gibt es zu diesem Material keine Freigabe."), true);
        }
        m["values"] = val;
        m["level"] = no ? "no" : care ? "care" : "ok";
        m["notes"] = QJsonArray::fromStringList(notes);
        v = m;
    }
    if (h.plate == "effect") // Das Muster praegt sich nur sauber ein, wenn die erste Schicht langsam fliesst.
        for (const char *key : {"initial_layer_speed", "initial_layer_infill_speed"})
            r.process[QLatin1String(key)] = text(qMin(30., r.process[QLatin1String(key)].toString("30").toDouble()));
    return r;
}
