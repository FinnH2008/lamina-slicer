#include "Thermo.h"
#include "GCode.h"

#include <QVarLengthArray>
#include <QtMath>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <string_view>

namespace {
using Line = std::string_view;

double number(Line s)
{
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    double v = 0;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}
bool starts(Line s, Line p) { return s.substr(0, p.size()) == p; }

template<typename F> void eachLine(const QByteArray &d, F f)
{
    const char *p = d.constData(), *end = p + d.size();
    while (p < end) {
        const char *q = static_cast<const char *>(memchr(p, '\n', size_t(end - p)));
        if (!q)
            q = end;
        Line l(p, size_t(q - p));
        if (!l.empty() && l.back() == '\r')
            l.remove_suffix(1);
        f(l);
        p = q + 1;
    }
}

struct Words { double x, y, z, e = 0, f = 0; bool hasF = false, hasXY = false; };
Words read(Line l, double x, double y, double z)
{
    Words w{x, y, z};
    l = l.substr(0, l.find(';'));
    for (size_t i = 2; i < l.size(); ++i) {
        if (l[i - 1] != ' ')
            continue;
        const double v = number(l.substr(i + 1, l.find(' ', i) - i - 1));
        switch (l[i]) {
        case 'X': w.x = v; w.hasXY = true; break;
        case 'Y': w.y = v; w.hasXY = true; break;
        case 'Z': w.z = v; break;
        case 'E': w.e = v; break;
        case 'F': w.f = v / 60; w.hasF = true; break;
        }
    }
    return w;
}

enum Kind : quint8 { Wall, Inside, Special }; // Aussenwand, alles andere, Glaetten und Tuerme
Kind kindOf(Line type)
{
    if (type == "Outer wall" || type == "Overhang wall" || type == "Top surface")
        return Wall;
    if (type == "Ironing" || type == "Custom" || type == "Bridge" || type == "Internal Bridge")
        return Special;
    return Inside;
}

struct Raw {                 // eine Schicht, wie die Engine sie liefert
    double z = 0, height = .2, seconds = 0;
    double volume = 0, rim = 0;     // mm3 Material, mm Aussenwand
    double time[3] = {}, path[3] = {};
    QVector<QPair<double, double>> flows; // mm3/s und Sekunden
    double fan = 0;
};

constexpr double Filament = M_PI * 1.75 * 1.75 / 4;

QVector<Raw> measure(const QByteArray &g, double accel, double total)
{
    QVector<Raw> out;
    double x = 0, y = 0, z = 0, feed = 50, dx = 0, dy = 0, before = 0;
    Kind kind = Special;
    bool changing = false;
    double fan = 0, prelude = 0;
    eachLine(g, [&](Line l) {
        if (l.empty())
            return;
        if (l[0] == ';') {
            if (l == ";LAYER_CHANGE") {
                Raw r;
                r.fan = fan;
                r.z = z;
                out << r;
                changing = true;
            } else if (out.isEmpty()) {
                return;
            } else if (starts(l, ";Z:")) {
                out.last().z = number(l.substr(3));
            } else if (starts(l, ";HEIGHT:") && changing) {
                out.last().height = number(l.substr(8));
            } else if (starts(l, ";TYPE:")) {
                kind = kindOf(l.substr(6));
            }
            return;
        }
        if (starts(l, "M106 S")) {
            fan = number(l.substr(6)) / 2.55;
            if (changing && !out.isEmpty())
                out.last().fan = fan;
            return;
        }
        if (starts(l, "M107")) {
            fan = 0;
            if (changing && !out.isEmpty())
                out.last().fan = 0;
            return;
        }
        if (starts(l, "M204 ")) {
            for (const char c : {'P', 'S'})
                if (const auto k = l.find(c); k != l.npos)
                    accel = qMax(50., number(l.substr(k + 1, l.find(' ', k) - k - 1)));
            return;
        }
        if (const auto k = l.find("ACCEL="); starts(l, "SET_VELOCITY_LIMIT") && k != l.npos) {
            accel = qMax(50., number(l.substr(k + 6, l.find(' ', k) - k - 6)));
            return;
        }
        if (!starts(l, "G1 ") && !starts(l, "G0 "))
            return;
        const auto w = read(l, x, y, z);
        if (w.hasF)
            feed = w.f;
        const double lx = w.x - x, ly = w.y - y, len = std::hypot(lx, ly, w.z - z);
        double t = 0;
        if (len > 1e-6 && feed > 0) {
            // An Ecken bremst der Drucker ab, auf geraden Folgen nicht.
            const double turn = len > 0 ? qBound(0., (lx * dx + ly * dy) / len, 1.) : 0, enter = qMin(before, feed) * turn;
            const double lost = std::pow(feed - enter, 2) / (2 * accel * feed) * 1.5;
            t = len / feed + qMin(lost, std::sqrt(len / accel));
            dx = lx / len;
            dy = ly / len;
            before = feed;
        } else if (w.e != 0 && feed > 0) {
            t = std::abs(w.e) / feed;
            before = 0;
        }
        if (out.isEmpty()) {
            prelude += t;
        } else {
            auto &r = out.last();
            r.seconds += t;
            if (w.e > 0 && w.hasXY && len > 1e-6) {
                changing = false;
                const double v = w.e * Filament;
                r.time[kind] += t;
                r.path[kind] += len;
                if (kind != Special) {
                    r.volume += v;
                    r.flows.append({v / len * feed, t});
                }
                if (kind == Wall)
                    r.rim += len;
            }
        }
        x = w.x; y = w.y; z = w.z;
    });
    // Die Engine kennt Ruck und Vorausschau genauer. Auf ihre Gesamtzeit abgleichen.
    double sum = prelude;
    for (const auto &r : std::as_const(out))
        sum += r.seconds;
    const double fix = sum > 0 && total > 0 ? qBound(.6, total / sum, 1.7) : 1;
    for (auto &r : out) {
        r.seconds *= fix;
        for (auto &t : r.time)
            t *= fix;
        for (auto &f : r.flows)
            f.second *= fix;
    }
    return out;
}

double typical(QVector<QPair<double, double>> flows)
{
    if (flows.isEmpty())
        return 0;
    std::sort(flows.begin(), flows.end());
    double all = 0, seen = 0;
    for (const auto &f : flows)
        all += f.second;
    for (const auto &f : flows)
        if ((seen += f.second) >= all * .7)
            return f.first;
    return flows.last().first;
}

// Stapel warmer Schichten. Rechnet die oberen Schichten, darunter bleibt die Temperatur stehen.
class Stack
{
public:
    Stack(const Thermo::Options &o) : m(o.stuff), m_bed(o.stuff.bed), m_air(o.enclosed ? 25 + (o.stuff.bed - 25) * .3 : 25) {}

    // Neue Schicht auflegen, seconds abkuehlen lassen. Liefert die Temperatur obenauf.
    double add(double height, double sides, double hot, double fan, double seconds)
    {
        m_h << height / 1000;
        m_side << sides * 1000; // 1/m
        m_t << hot;
        return cool(fan, seconds);
    }
    double air() const { return m_air; }

private:
    static constexpr int Deep = 48;
    double cool(double fan, double seconds)
    {
        const int n = int(m_t.size()), from = qMax(0, n - Deep), k = n - from;
        // Waermeuebergang in W/m2K: ruhende Luft mit Strahlung bis voller Bauteilluefter
        const double wind = std::pow(qBound(0., fan / 100, 1.), .7), top = 12 + 118 * wind, side = 12 + 58 * wind;
        QVarLengthArray<double, 64> a(k), b(k), c(k), d(k);
        constexpr int Steps = 10;
        double done = 0;
        for (int s = 1; s <= Steps; ++s) { // am Anfang feiner, dort passiert am meisten
            const double to = seconds * s * s / (Steps * Steps), dt = qMax(1e-4, to - done);
            done = to;
            for (int i = 0; i < k; ++i) {
                const int j = from + i;
                const double mass = m.density * m.heat * m_h[j] / dt;
                const double below = j > 0 ? 2 * m.conduct / (m_h[j] + m_h[j - 1]) : 2 * m.conduct / m_h[j];
                const double above = i + 1 < k ? 2 * m.conduct / (m_h[j] + m_h[j + 1]) : 0;
                // Nur nahe der Duese blaest der Luefter voll, weiter unten steht die Luft eher.
                const double depth = (k - 1 - i) * m_h[j] * 1000, loss = (12 + (side - 12) * std::exp(-depth / 6)) * m_side[j] * m_h[j];
                const double open = i + 1 == k ? top : 0;
                a[i] = i ? -below : 0;
                c[i] = -above;
                b[i] = mass + below + above + loss + open;
                d[i] = mass * m_t[j] + (loss + open) * m_air + (i ? 0 : below * (j > 0 ? m_t[j - 1] : m_bed));
            }
            for (int i = 1; i < k; ++i) {
                const double f = a[i] / b[i - 1];
                b[i] -= f * c[i - 1];
                d[i] -= f * d[i - 1];
            }
            for (int i = k - 1; i >= 0; --i)
                m_t[from + i] = (d[i] - (i + 1 < k ? c[i] * m_t[from + i + 1] : 0)) / b[i];
        }
        return m_t.last();
    }
    Thermo::Stuff m;
    double m_bed, m_air;
    QVector<double> m_h, m_side, m_t;
};
}

Thermo::Stuff Thermo::stuffOf(const QJsonObject &material, const QJsonObject &base)
{
    const auto v = material["values"].toObject();
    const auto n = [&v](const char *key, double other) { return v[QLatin1String(key)].toDouble(other); };
    Stuff s;
    s.nozzle = n("nozzle", 215);
    s.first = n("nozzleFirst", s.nozzle);
    s.low = n("low", 190);
    s.high = n("high", 240);
    s.bed = n("bed", 60);
    s.maxFlow = n("maxFlow", 10);
    s.fanMin = n("fanMin", 50);
    s.fanMax = qMax(s.fanMin, n("fanMax", 100));
    s.density = n("density", 1.24) * 1000;
    const auto off = base["close_fan_the_first_x_layers"];
    s.fanOff = (off.isArray() ? off.toArray().first() : off).toString("1").toInt();
    // Waermekapazitaet, Leitfaehigkeit und die Temperatur, unter der es formstabil ist (nahe am Glasuebergang)
    struct Row { const char *type; double heat, conduct, firm; };
    static const Row rows[] = {{"PLA", 1800, .16, 65}, {"PETG", 1700, .19, 85}, {"PCTG", 1700, .19, 85}, {"PET", 1700, .2, 90}, {"ABS", 1900, .17, 110},
                               {"ASA", 1900, .17, 110}, {"PC", 1750, .2, 145}, {"PA", 2100, .24, 130}, {"PPS", 1900, .28, 130},
                               {"PPA", 2000, .25, 130}, {"TPU", 1900, .19, 80}, {"PVA", 1900, .2, 65}, {"HIPS", 1700, .16, 100}, {"PP", 2100, .17, 100}};
    const QString type = material["type"].toString();
    const Row *best = nullptr;
    for (const auto &r : rows)
        if (type.startsWith(QLatin1String(r.type)) && (!best || strlen(r.type) > strlen(best->type)))
            best = &r;
    if (best) {
        s.heat = best->heat;
        s.conduct = best->conduct;
        s.firm = best->firm;
    }
    // Auf dem Bett kann nichts kaelter werden als das Bett.
    s.firm = qMax(s.firm, s.bed + 8);
    return s;
}

double Thermo::unmelted(const Stuff &s, double flow)
{
    if (flow <= 0 || s.maxFlow <= 0)
        return 0;
    // Reihe der Graetz-Loesung bei gleichmaessigem Durchlauf. Die Heizlaenge steckt in maxFlow:
    // Dort fehlen dem Strang im Mittel 11,5 % bis zur Wandtemperatur, mehr gibt ueblich Unterextrusion.
    const double fo = .31 * s.maxFlow / flow;
    double sum = 0;
    for (const double root : {2.4048, 5.5201, 8.6537, 11.7915, 14.9309})
        sum += 4 / (root * root) * std::exp(-root * root * fo);
    return qMin(sum, .95);
}

double Thermo::nozzleFor(const Options &o, double flow)
{
    const auto &s = o.stuff;
    const double usual = 1 - unmelted(s, s.maxFlow * .7), want = (s.nozzle - 25) * usual / (1 - unmelted(s, flow)) + 25;
    const double low = qMin(s.nozzle, qMax(s.low, s.nozzle - 10)), high = qMax(s.nozzle, qMin(qMin(s.high, o.hottest), s.nozzle + 12));
    return qBound(low, want, high);
}

QByteArray Thermo::run(const QByteArray &g, const Options &o, Report *report)
{
    const auto &s = o.stuff;
    const auto stats = SliceStats::parse(g);
    const auto raw = measure(g, o.accel, stats.seconds);
    const int n = int(raw.size());
    if (n < 2)
        return g;

    // 1. Duese: was jede Schicht braucht, dann sanft verbunden. Lieber etwas zu warm als zu kalt.
    QVector<double> heat(n);
    for (int i = 0; i < n; ++i)
        heat[i] = i == 0 ? s.first : !o.heatLive || raw[i].flows.isEmpty() ? s.nozzle : nozzleFor(o, typical(raw[i].flows));
    if (o.heatLive) {
        constexpr double Rise = 1.2, Fall = .6, Step = .5; // Grad je Sekunde und hoechstens je Schicht, sonst sieht man Glanzstreifen
        for (int i = n - 2; i >= 1; --i)
            heat[i] = qMax(heat[i], heat[i + 1] - qMin(Step, Rise * raw[i].seconds));
        for (int i = 2; i < n; ++i)
            heat[i] = qMax(heat[i], heat[i - 1] - qMin(Step, Fall * raw[i].seconds));
    }

    // 2. Kuehlung: erst Luft, dann Zeit.
    Report r;
    r.firm = s.firm;
    Stack stack(o);
    QVector<double> inside(n, 1), wall(n, 1);
    double fan = 0;
    for (int i = 0; i < n; ++i) {
        const auto &l = raw[i];
        Layer out;
        out.z = l.z;
        out.height = l.height;
        out.flow = typical(l.flows);
        out.nozzle = heat[i];
        const double area = qMax(.5, l.volume / qMax(.02, l.height)), sides = qMin(8., l.rim / area);
        const double lowest = i < s.fanOff ? l.fan : s.fanMin, most = i < s.fanOff ? l.fan : s.fanMax;
        const auto after = [&](double air, double seconds) {
            auto probe = stack;
            return probe.add(l.height, sides, heat[i], air, seconds);
        };
        double seconds = l.seconds, need = lowest;
        if (l.volume > 0 && after(lowest, seconds) > s.firm) {
            need = most;
            if (most > lowest && after(most, seconds) < s.firm) {
                double a = lowest, b = most;
                for (int k = 0; k < 7; ++k)
                    (after((a + b) / 2, seconds) > s.firm ? a : b) = (a + b) / 2;
                need = b;
            }
        }
        fan = i <= s.fanOff ? need : qBound(fan - 8, need, fan + 25); // Luefter wechselt weich, nach oben schneller
        if (l.volume > 0 && i >= s.fanOff && after(fan, seconds) > s.firm) {
            // So viel Zeit gibt das kleinste erlaubte Tempo her.
            const double in = qMax(l.time[Inside], l.path[Inside] / o.slowest), rim = qMax(l.time[Wall], l.path[Wall] / o.slowest);
            const double longest = l.seconds + in - l.time[Inside] + rim - l.time[Wall];
            double a = seconds, b = longest;
            if (after(fan, longest) < s.firm) {
                for (int k = 0; k < 9; ++k)
                    (after(fan, (a + b) / 2) > s.firm ? a : b) = (a + b) / 2;
            }
            seconds = b;
            // Zuerst wird innen gebremst. Die Aussenwand behaelt ihr Tempo, solange es reicht.
            double extra = seconds - l.seconds;
            const double first = qMin(extra, in - l.time[Inside]);
            if (first > 0)
                inside[i] = l.time[Inside] / (l.time[Inside] + first);
            extra -= first;
            if (extra > 1e-6 && l.time[Wall] > 0)
                wall[i] = l.time[Wall] / (l.time[Wall] + extra);
        }
        out.fan = fan;
        out.seconds = seconds;
        out.slowed = seconds > 0 ? l.seconds / seconds : 1;
        out.surface = l.volume > 0 ? stack.add(l.height, sides, heat[i], fan, seconds) : r.layers.isEmpty() ? s.bed : r.layers.last().surface;
        if (out.surface > s.firm + 4)
            ++r.soft;
        r.added += seconds - l.seconds;
        r.layers << out;
    }
    r.coolest = r.hottest = heat[1];
    for (int i = 1; i < n; ++i) {
        r.coolest = qMin(r.coolest, heat[i]);
        r.hottest = qMax(r.hottest, heat[i]);
    }

    // 3. In den G-Code schreiben.
    QByteArray out;
    out.reserve(g.size() + n * 40);
    double x = 0, y = 0, z = 0, asked = 0, sent = 0, engineFan = 0, late = 0, spread = 0;
    int layer = -1, told = -1, blown = -1;
    Kind kind = Special;
    bool changing = false, wiping = false, over = false;
    const auto speak = [&](double f) { out += "G1 F" + QByteArray::number(f * 60, 'f', 0) + "\n"; sent = f; };
    const auto blow = [&](double percent) {
        const int v = qRound(percent * 2.55);
        if (v == blown)
            return;
        blown = v;
        out += "M106 S" + QByteArray::number(v) + "\n";
    };
    eachLine(g, [&](Line l) {
        const auto copy = [&] { out.append(l.data(), qsizetype(l.size())); out += '\n'; };
        if (over || l.empty())
            return copy();
        if (l[0] == ';') {
            copy();
            if (l == ";LAYER_CHANGE") {
                late += spread;
                ++layer;
                spread = layer < n ? r.layers[layer].seconds - raw[layer].seconds : 0;
                changing = true;
                if (layer >= 1 && layer < n) {
                    const int t = qRound(heat[layer]);
                    if (o.heatLive && (told < 0 || t != told)) {
                        out += "M104 S" + QByteArray::number(t) + " ; Lamina Rechenkern\n";
                        told = t;
                    }
                }
            } else if (starts(l, ";TYPE:")) {
                kind = kindOf(l.substr(6));
                over = layer >= n - 1 && l == ";TYPE:Custom"; // Endcode gehoert dem Drucker
            } else if (starts(l, ";WIPE_START")) {
                wiping = true;
            } else if (starts(l, ";WIPE_END")) {
                wiping = false;
            } else if (starts(l, "; filament end gcode")) {
                over = true;
            }
            return;
        }
        if (layer < 0)
            return copy();
        if (starts(l, "M106 S") || starts(l, "M107")) {
            const double v = starts(l, "M107") ? 0 : number(l.substr(6)) / 2.55, mine = r.layers[qMin(layer, n - 1)].fan;
            if (changing || qAbs(v - engineFan) < .8) { // Grundluefter der Schicht: gehoert dem Rechenkern
                if (changing)
                    engineFan = v;
                return blow(mine);
            }
            return blow(v > engineFan ? qMax(v, mine) : v); // Ueberhang, Bruecke oder Stuetze
        }
        if (o.heatLive && starts(l, "M104 S") && layer >= 1 && number(l.substr(6)) > 0) // Ausschalten bleibt immer stehen
            return; // Wechsel nach der ersten Schicht steht schon da
        if (starts(l, "M73 ")) { // verbleibende Minuten
            const auto k = l.find(" R");
            if (k == l.npos)
                return copy();
            const double rest = number(l.substr(k + 2)) + (r.added - late) / 60;
            out.append(l.data(), qsizetype(k + 2));
            out += QByteArray::number(qRound(rest)) + "\n";
            return;
        }
        if (!starts(l, "G1 ") && !starts(l, "G0 "))
            return copy();
        const auto w = read(l, x, y, z);
        if (w.hasF)
            asked = w.f;
        const bool lays = w.e > 0 && w.hasXY;
        if (lays && changing) {
            changing = false;
            blow(r.layers[qMin(layer, n - 1)].fan);
        }
        const double k = kind == Wall ? wall[qMin(layer, n - 1)] : kind == Inside ? inside[qMin(layer, n - 1)] : 1;
        if (lays && !wiping && k < .995) {
            const double want = qMin(asked, qMax(o.slowest, asked * k));
            if (w.hasF) { // Tempo steht in derselben Zeile
                const auto f = l.find(" F");
                out.append(l.data(), qsizetype(f + 2));
                out += QByteArray::number(want * 60, 'f', 0);
                const auto e = l.find(' ', f + 1);
                if (e != l.npos)
                    out.append(l.data() + e, qsizetype(l.size() - e));
                out += '\n';
                sent = want;
            } else {
                if (qAbs(sent - want) > .02)
                    speak(want);
                copy();
            }
        } else {
            if (w.hasF)
                sent = w.f;
            else if (qAbs(sent - asked) > .02)
                speak(asked);
            copy();
        }
        x = w.x; y = w.y; z = w.z;
    });
    PostProcess::addTime(&out, r.added);
    if (report)
        *report = r;
    return out;
}
