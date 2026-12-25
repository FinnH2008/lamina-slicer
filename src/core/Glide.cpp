#include "Glide.h"

#include <QHash>
#include <QtMath>
#include <array>
#include <charconv>
#include <cstring>
#include <string_view>

namespace {
constexpr double G = .2; // Raster, mm
constexpr float None = -1e6f;

double number(std::string_view s)
{
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    double v = 0;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}
bool starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

struct Grid {
    double x0 = 0, y0 = 0;
    int w = 0, h = 0;
    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    qsizetype at(int x, int y) const { return qsizetype(y) * w + x; }
    int cx(double x) const { return int(std::floor((x - x0) / G + .5)); }
    int cy(double y) const { return int(std::floor((y - y0) / G + .5)); }
    double px(int x) const { return x0 + x * G; }
    double py(int y) const { return y0 + y * G; }
};

struct Point { double x, y, z, fill; }; // fill: Dicke der Haut an dieser Stelle
using Stroke = QVector<Point>;

class Work {
public:
    Work(const QVector<Mesh> &meshes, const Glide::Options &o) : o(o)
    {
        QVector3D lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
        for (const auto &m : meshes)
            for (const auto &p : m.v) {
                lo = {qMin(lo.x(), p.x()), qMin(lo.y(), p.y()), 0};
                hi = {qMax(hi.x(), p.x()), qMax(hi.y(), p.y()), 0};
            }
        if (lo.x() > hi.x())
            return;
        g.x0 = lo.x() - 4;
        g.y0 = lo.y() - 4;
        g.w = int((hi.x() - lo.x() + 8) / G) + 2;
        g.h = int((hi.y() - lo.y() + 8) / G) + 2;
        const auto n = qsizetype(g.w) * g.h;
        shape.fill(None, n);
        for (const auto &m : meshes)
            for (qsizetype i = 0; i + 2 < m.v.size(); i += 3)
                raster(m.v[i], m.v[i + 1], m.v[i + 2]);
        plan();
    }
    // done: im letzten Abschnitt schon einmal ueberstrichen
    bool useful() const { return open > 0; }

    // Merkt sich, was schon gedruckt ist.
    void deposit(double ax, double ay, double az, double bx, double by, double bz, double width, quint8 owner)
    {
        const double len = std::hypot(bx - ax, by - ay);
        const int steps = qMax(1, int(std::ceil(len / G))), r = int(width / 2 / G);
        for (int i = 0; i <= steps; ++i) {
            const double t = double(i) / steps;
            const int x = g.cx(ax + (bx - ax) * t), y = g.cy(ay + (by - ay) * t);
            const float z = float(az + (bz - az) * t);
            for (int v = y - r; v <= y + r; ++v)
                for (int u = x - r; u <= x + r; ++u)
                    if (g.in(u, v) && printed[g.at(u, v)] < z) {
                        printed[g.at(u, v)] = z;
                        owners[g.at(u, v)] = owner;
                    }
        }
    }

    // Alle Striche fuer Schraegen, die bis zur Hoehe top fertig sind.
    struct Patch { quint8 owner; QVector<Stroke> strokes; double steep; };
    QVector<Patch> band(double top);
    double lowest(double top) const // tiefste noch offene Stelle
    {
        double z = 1e9;
        for (const auto i : cells)
            if (tip[i] <= top)
                z = qMin(z, double(tip[i]));
        return z;
    }
    double area = 0, blocked = 0;

private:
    void raster(const QVector3D &a, const QVector3D &b, const QVector3D &c)
    {
        const double d = double(b.y() - c.y()) * (a.x() - c.x()) + double(c.x() - b.x()) * (a.y() - c.y());
        if (std::abs(d) < 1e-9)
            return;
        const auto [xa, xb] = std::minmax({a.x(), b.x(), c.x()});
        const auto [ya, yb] = std::minmax({a.y(), b.y(), c.y()});
        for (int y = int(std::ceil((ya - g.y0) / G)); y <= int((yb - g.y0) / G); ++y)
            for (int x = int(std::ceil((xa - g.x0) / G)); x <= int((xb - g.x0) / G); ++x) {
                const double X = g.px(x), Y = g.py(y);
                const double u = ((b.y() - c.y()) * (X - c.x()) + (c.x() - b.x()) * (Y - c.y())) / d;
                const double v = ((c.y() - a.y()) * (X - c.x()) + (a.x() - c.x()) * (Y - c.y())) / d;
                if (u < -1e-6 || v < -1e-6 || u + v > 1 + 1e-6 || !g.in(x, y))
                    continue;
                auto &s = shape[g.at(x, y)];
                s = qMax(s, float(u * a.z() + v * b.z() + (1 - u - v) * c.z()));
            }
    }
    void plan();
    bool reachable(int x, int y) const;

    const Glide::Options o;
    Grid g;
    QVector<float> shape, tip, steep, printed; // Sollform, Hoehe der Duesenspitze, Steigung (tan), Gedrucktes
    QVector<quint8> sector, owners;            // Himmelsrichtung der Steigung
    QVector<char> done;
    QVector<qsizetype> cells;                  // Stellen, die geglaettet werden sollen
    qsizetype open = 0;
};

void Work::plan()
{
    const auto n = shape.size();
    tip.fill(None, n);
    steep.fill(0, n);
    printed.fill(0, n);
    owners.fill(0, n);
    sector.fill(255, n);
    done.fill(0, n);
    const double limit = std::tan(qDegreesToRadians(o.steepest)), least = std::tan(qDegreesToRadians(.7));
    const int r = int(std::ceil(o.flat / G));
    QVector<float> gx(n, 0), gy(n, 0);
    for (int y = r; y < g.h - r; ++y)
        for (int x = r; x < g.w - r; ++x) {
            const auto i = g.at(x, y);
            if (shape[i] < .1f)
                continue;
            // Steigung aus den Nachbarn. Ragt eine Kante hinein, zaehlt die flachere Seite.
            const auto slope = [&](qsizetype back, qsizetype fore) {
                const double a = shape[i] - shape[back], b = shape[fore] - shape[i];
                return (std::abs(a) < std::abs(b) ? a : b) / G;
            };
            const double sx = slope(i - 1, i + 1), sy = slope(i - g.w, i + g.w), s = std::hypot(sx, sy);
            if (s > limit)
                continue;
            // Die ebene Spitze liegt auf der hoechsten Stelle unter ihr auf.
            double z = shape[i];
            bool edge = false;
            for (int k = 0; k < 16; ++k) {
                const double a = k * M_PI / 8, ux = (g.px(x) + o.flat * std::cos(a) - g.x0) / G,
                             uy = (g.py(y) + o.flat * std::sin(a) - g.y0) / G;
                const int ix = int(ux), iy = int(uy);
                const double fx = ux - ix, fy = uy - iy;
                const auto q = g.at(ix, iy);
                const float c[4] = {shape[q], shape[q + 1], shape[q + g.w], shape[q + g.w + 1]};
                z = qMax(z, (c[0] * (1 - fx) + c[1] * fx) * (1 - fy) + (c[2] * (1 - fx) + c[3] * fx) * fy);
            }
            // Bis kurz vor die Kante, darueber hinaus wuerde nur Material vom Rand geschoben.
            for (const auto d : {qsizetype(1), qsizetype(-1), qsizetype(g.w), qsizetype(-g.w)})
                edge = edge || shape[i + d] < shape[i] - G * limit - .1;
            // Beruehrt die Spitze die Flaeche nicht, liegt hier ein Detail: Finger weg.
            if (edge || z - shape[i] > o.flat * s + .08)
                continue;
            tip[i] = float(z + o.skin);
            steep[i] = float(s);
            gx[i] = float(sx);
            gy[i] = float(sy);
        }
    // Richtung ueber rund zwei Millimeter mitteln, sonst zerfaellt eine koernige Flaeche in Schnipsel.
    const auto blur = [&](QVector<float> &f) {
        const int R = 5;
        for (int pass = 0; pass < 2; ++pass) {
            const qsizetype step = pass ? g.w : 1;
            const int lines = pass ? g.w : g.h, len = pass ? g.h : g.w;
            QVector<double> sum(len + 1);
            for (int l = 0; l < lines; ++l) {
                const qsizetype base = pass ? l : qsizetype(l) * g.w;
                for (int k = 0; k < len; ++k)
                    sum[k + 1] = sum[k] + f[base + k * step];
                for (int k = 0; k < len; ++k)
                    f[base + k * step] = float(sum[qMin(len, k + R + 1)] - sum[qMax(0, k - R)]);
            }
        }
    };
    blur(gx);
    blur(gy);
    for (qsizetype i = 0; i < n; ++i) {
        if (tip[i] == None)
            continue;
        // Ganz ebene Flaechen buegelt die Engine. Eine flache Kuppe mitten im Gewoelbe gehoert aber dazu.
        if (steep[i] < least && std::hypot(gx[i], gy[i]) < least * 20) {
            tip[i] = None;
            continue;
        }
        sector[i] = quint8(int(std::floor(std::atan2(gy[i], gx[i]) / (M_PI / 4) + 8.5)) % 8);
        cells << i;
    }
    open = cells.size();
}

bool Work::reachable(int x, int y) const
{
    static const auto ring = [] {
        std::array<std::array<double, 2>, 16> a;
        for (int k = 0; k < 16; ++k)
            a[k] = {std::cos(k * M_PI / 8), std::sin(k * M_PI / 8)};
        return a;
    }();
    const auto i = g.at(x, y);
    const double z = tip[i], rise = std::tan(qDegreesToRadians(o.cone)), slack = o.layer * .6 + .05 + steep[i] * G * 1.5; // Raster ist grob
    if (printed[i] < shape[i] - 1.3 * o.layer) // dort liegt noch nichts zum Glaetten
        return false;
    if (printed[i] > z + slack)
        return false;
    for (double r = G; r < o.flat + o.band / rise + G; r += G)
        for (const auto &d : ring) {
            const int u = g.cx(g.px(x) + r * d[0]), v = g.cy(g.py(y) + r * d[1]);
            if (g.in(u, v) && printed[g.at(u, v)] > z + slack + qMax(0., r - o.flat) * rise)
                return false;
        }
    return true;
}

QVector<Work::Patch> Work::band(double top)
{
    QVector<qsizetype> now, rest;
    QHash<qsizetype, int> part; // Stelle -> Flaechenstueck
    for (const auto i : cells) {
        if (tip[i] > top + 1e-4) {
            rest << i;
            continue;
        }
        const bool again = done[i];
        if (reachable(int(i % g.w), int(i / g.w))) {
            now << i;
            // Der naechste Abschnitt setzt ein Stueck tiefer an. Sonst bliebe an der Grenze eine Naht,
            // weil die Spitze jede Stelle erst von weiter unten her platt drueckt.
            if (!again && tip[i] > top - (o.flat + 3 * G) * steep[i] - .02) {
                done[i] = 1;
                rest << i;
            }
            part[i] = -1;
        } else if (!again) {
            blocked += G * G;
        }
    }
    cells = rest;
    struct Piece { QVector<qsizetype> cells; };
    QVector<Piece> pieces;
    const std::array<qsizetype, 8> near{1, -1, g.w, -g.w, g.w + 1, g.w - 1, -g.w + 1, -g.w - 1};
    for (const auto s : now) {
        if (part[s] != -1)
            continue;
        Piece p;
        p.cells << s;
        part[s] = int(pieces.size());
        for (qsizetype k = 0; k < p.cells.size(); ++k)
            for (const auto d : near) {
                const auto q = p.cells[k] + d;
                const auto it = part.find(q);
                if (it != part.end() && *it == -1 && sector[q] == sector[s] && owners[q] == owners[s]) {
                    *it = int(pieces.size());
                    p.cells << q;
                }
            }
        pieces << p;
    }
    // Schnipsel dem groessten Nachbarn zuschlagen.
    const int tiny = int(6 / (G * G));
    for (int round = 0; round < 2; ++round)
        for (int k = 0; k < pieces.size(); ++k) {
            if (pieces[k].cells.isEmpty() || pieces[k].cells.size() >= tiny)
                continue;
            int best = -1;
            for (const auto c : pieces[k].cells)
                for (const auto d : near) {
                    const int q = part.value(c + d, -1);
                    if (q >= 0 && q != k && owners[c] == owners[c + d] && (best < 0 || pieces[q].cells.size() > pieces[best].cells.size()))
                        best = q;
                }
            if (best < 0)
                continue;
            for (const auto c : pieces[k].cells)
                part[c] = best;
            pieces[best].cells += pieces[k].cells;
            pieces[k].cells.clear();
        }
    QVector<Patch> out;
    for (int k = 0; k < pieces.size(); ++k) {
        const auto &p = pieces[k];
        if (p.cells.size() < int(1.5 / (G * G)))
            continue;
        // Striche laufen die Steigung hinauf und hinunter.
        const double a = [&] {
            QHash<int, int> votes;
            for (const auto c : p.cells)
                ++votes[sector[c]];
            int best = 0, most = 0;
            for (auto it = votes.begin(); it != votes.end(); ++it)
                if (it.value() > most) { most = it.value(); best = it.key(); }
            double x = 0, y = 0;
            for (const auto c : p.cells)
                if (sector[c] == best) {
                    x += shape[c + 1] - shape[c - 1];
                    y += shape[c + g.w] - shape[c - g.w];
                }
            return x == 0 && y == 0 ? best * M_PI / 4 : std::atan2(y, x);
        }();
        const double ux = std::cos(a), uy = std::sin(a);
        double s0 = 1e9, s1 = -1e9, t0 = 1e9, t1 = -1e9, worst = 0;
        for (const auto c : p.cells) {
            const double x = g.px(int(c % g.w)), y = g.py(int(c / g.w)), s = x * ux + y * uy, t = y * ux - x * uy;
            s0 = qMin(s0, s); s1 = qMax(s1, s);
            t0 = qMin(t0, t); t1 = qMax(t1, t);
            worst = qMax(worst, double(steep[c]));
        }
        const auto height = [&](double x, double y) {
            const double fx = (x - g.x0) / G, fy = (y - g.y0) / G;
            const int ix = int(fx), iy = int(fy);
            const auto q = g.at(ix, iy);
            const auto mid = tip[g.at(g.cx(x), g.cy(y))];
            const auto z = [&](qsizetype i) { return tip[i] == None || std::abs(tip[i] - mid) > .5f ? mid : tip[i]; };
            const double u = fx - ix, v = fy - iy;
            return (z(q) * (1 - u) + z(q + 1) * u) * (1 - v) + (z(q + g.w) * (1 - u) + z(q + g.w + 1) * u) * v;
        };
        const auto factor = [&](double x) {
            for (const auto &f : o.fields)
                if (x < f.first)
                    return f.second;
            return 1.;
        };
        // Fehlendes Material, ueber gut eine Stufe gemittelt: die Duese schiebt es von den Kanten in die Taeler.
        const auto missing = [&](double x, double y) {
            const int cx = g.cx(x), cy = g.cy(y);
            double sum = 0;
            int n = 0;
            for (int v = -1; v <= 1; ++v)
                for (int u = -1; u <= 1; ++u) {
                    const auto q = g.at(cx + u, cy + v);
                    if (!g.in(cx + u, cy + v) || tip[q] == None)
                        continue;
                    sum += qBound(-o.layer, double(shape[q] + o.skin - printed[q]), o.layer);
                    ++n;
                }
            // Auf steilen Stufen sind die Taeler schmal und auf dem groben Raster zu flach.
            return qBound(.01, n ? sum / n : .01, o.layer * .8) * (1 + o.gain * steep[g.at(cx, cy)]) * factor(x);
        };
        QVector<QVector<Stroke>> lines;
        for (double t = t0 + o.spacing / 2; t <= t1; t += o.spacing) {
            QVector<Stroke> row;
            Stroke cur;
            const auto flush = [&] {
                if (cur.size() > 2) {
                    // Was auf einer Geraden liegt, faellt weg.
                    Stroke slim{cur.first()};
                    for (int i = 1; i + 1 < cur.size(); ++i) {
                        const auto &q = slim.last();
                        const double l = std::hypot(cur[i + 1].x - q.x, cur[i + 1].y - q.y), m = std::hypot(cur[i].x - q.x, cur[i].y - q.y);
                        if (std::abs(q.z + (cur[i + 1].z - q.z) * m / l - cur[i].z) > .004 || std::abs(q.fill - cur[i].fill) > .01 || l > 4)
                            slim << cur[i];
                    }
                    slim << cur.last();
                    row << slim;
                }
                cur.clear();
            };
            for (double s = s0; s <= s1; s += G) {
                const double x = s * ux - t * uy, y = s * uy + t * ux;
                const int cx = g.cx(x), cy = g.cy(y);
                if (g.in(cx, cy) && part.value(g.at(cx, cy), -1) == k)
                    cur.append({x, y, height(x, y), missing(x, y)});
                else
                    flush();
            }
            flush();
            lines << row;
        }
        // Benachbarte Striche haengen aneinander: hinauf, ein Stueck zur Seite, hinunter.
        Patch patch{owners[p.cells.first()], {}, worst};
        for (int first = 0; first < lines.size(); ++first)
            while (!lines[first].isEmpty()) {
                Stroke chain = lines[first].takeFirst();
                for (int l = first + 1; l < lines.size(); ++l) {
                    int best = -1;
                    bool turn = false;
                    double near = 1;
                    for (int i = 0; i < lines[l].size(); ++i)
                        for (const bool end : {false, true}) {
                            const auto &q = end ? lines[l][i].last() : lines[l][i].first();
                            const double d = std::hypot(q.x - chain.last().x, q.y - chain.last().y);
                            if (d < near) { near = d; best = i; turn = end; }
                        }
                    if (best < 0)
                        break;
                    auto next = lines[l].takeAt(best);
                    if (turn)
                        std::reverse(next.begin(), next.end());
                    chain += next;
                }
                patch.strokes << chain;
            }
        area += double(std::count_if(p.cells.begin(), p.cells.end(), [this](qsizetype c) { return !done[c]; })) * G * G;
        if (!patch.strokes.isEmpty())
            out << patch;
    }
    return out;
}

QByteArray num(double v, int digits)
{
    auto s = QByteArray::number(v, 'f', digits);
    while (s.endsWith('0'))
        s.chop(1);
    if (s.endsWith('.'))
        s.chop(1);
    return s == "-0" ? "0" : s;
}

QByteArray duration(double t)
{
    qint64 s = qRound64(t);
    QByteArray out;
    if (s >= 86400)
        out += QByteArray::number(s / 86400) + "d ";
    if (s >= 3600)
        out += QByteArray::number(s / 3600 % 24) + "h ";
    if (s >= 60)
        out += QByteArray::number(s / 60 % 60) + "m ";
    return out + QByteArray::number(s % 60) + "s";
}
}

QByteArray Glide::run(const QByteArray &in, const QVector<Mesh> &meshes, const Options &o, Report *report)
{
    Report r;
    Work work(meshes, o);
    if (!work.useful())
        return in;

    QByteArray out;
    out.reserve(in.size() + in.size() / 2);
    double x = 0, y = 0, z = 0, feed = 1200, held = 0; // held: gerade zurueckgezogenes Filament
    double width = .42, top = 0, printedTop = 0, finished = 0;
    bool relative = true, custom = true, begun = false, over = false;
    QByteArray type = ";TYPE:Custom", wide, accel, fan;
    QVector<QByteArray> names{{}};
    quint8 owner = 0;
    struct Mark { qsizetype at, length; double done; };
    QVector<Mark> marks; // Fortschrittszeilen, die erst am Ende stimmen koennen

    const auto speed = [&](double v) { return QByteArray::number(qRound(v * 60)); };
    const auto sweep = [&](bool last) {
        if (printedTop <= 0 || (!last && printedTop - finished < o.band))
            return;
        const auto patches = work.band(last ? 1e6 : printedTop);
        finished = printedTop;
        if (patches.isEmpty())
            return;
        const double safe = printedTop + .6, home[3] = {x, y, z};
        out += "; Lamina Glattzug bis " + num(printedTop, 2) + " mm\n;TYPE:Ironing\n;WIDTH:" + num(o.spacing, 3) + "\n;HEIGHT:"
            + num(o.layer, 3) + "\n";
        const auto pull = [&](double to) {
            if (std::abs(held - to) > 1e-6)
                out += "G1 E" + num(held - to, 5) + " F2400\n";
            held = to;
        };
        const double before = held;
        if (last && !fan.isEmpty())
            out += fan + "\n";
        out += accel.startsWith("SET_") ? "SET_VELOCITY_LIMIT ACCEL=" + QByteArray::number(int(o.accel)) + " ACCEL_TO_DECEL="
                                              + QByteArray::number(int(o.accel / 2)) + "\n"
                                        : "M204 S" + QByteArray::number(int(o.accel)) + "\n";
        const double area = M_PI * .875 * .875;
        const auto rise = [&](double to) {
            out += "G1 Z" + num(to, 3) + " F" + speed(o.liftSpeed) + "\n";
            r.seconds += std::abs(to - z) / o.liftSpeed;
            z = to;
        };
        for (const auto &p : patches) {
            const auto &name = names[p.owner];
            if (!name.isEmpty())
                out += "EXCLUDE_OBJECT_START NAME=" + name + "\n";
            // Steil bergauf begrenzt die Z-Achse das Tempo.
            const double v = p.steep > 0 ? qMin(o.speed, o.liftSpeed / p.steep) : o.speed;
            for (const auto &s : p.strokes) {
                pull(qMax(held, o.retract));
                if (z < safe)
                    rise(safe);
                const auto &a = s.first();
                out += "G1 X" + num(a.x, 3) + " Y" + num(a.y, 3) + " F9000\n";
                r.seconds += std::hypot(a.x - x, a.y - y) / 150 + .15;
                x = a.x; y = a.y;
                rise(a.z);
                pull(0);
                out += "G1 F" + speed(v) + "\n";
                double left = 0; // Rest des Weges bergab. Dort laeuft der Fluss aus, sonst staut sich Material am Ende.
                QVector<double> tail(s.size(), 0);
                for (qsizetype i = s.size() - 1; i > 0; --i) {
                    left = s[i].z < s[i - 1].z ? left + std::hypot(s[i].x - s[i - 1].x, s[i].y - s[i - 1].y) : 0;
                    tail[i] = left;
                }
                for (qsizetype i = 1; i < s.size(); ++i) {
                    const double l = std::sqrt((s[i].x - x) * (s[i].x - x) + (s[i].y - y) * (s[i].y - y) + (s[i].z - z) * (s[i].z - z));
                    if (l < 1e-4)
                        continue;
                    // Bergab streicht die Hinterkante der Spitze das frische Material genau auf Flaechenhoehe.
                    // Bergauf klafft hinter ihr ein Spalt, da bliebe es uneben liegen. Also traegt nur bergab auf.
                    const double down = qBound(0., 1 - (s[i].z - z) / l / .05, 2.);
                    const double thick = (s[i].fill + s[i - 1].fill) / 2 * o.flow * down * qBound(0., tail[i] / o.taper, 1.);
                    out += "G1 X" + num(s[i].x, 3) + " Y" + num(s[i].y, 3) + " Z" + num(s[i].z, 3);
                    if (thick > .001)
                        out += " E" + num(l * o.spacing * thick / area, 5);
                    out += '\n';
                    r.seconds += l / v;
                    r.grams += l * o.spacing * thick * .00124;
                    x = s[i].x; y = s[i].y; z = s[i].z;
                }
                ++r.strokes;
            }
            pull(qMax(held, o.retract));
            rise(safe);
            if (!name.isEmpty())
                out += "EXCLUDE_OBJECT_END NAME=" + name + "\n";
        }
        // Alles so hinterlassen, wie die Engine es erwartet.
        out += "G1 X" + num(home[0], 3) + " Y" + num(home[1], 3) + " F9000\n";
        rise(qMax(home[2], printedTop));
        x = home[0]; y = home[1];
        if (home[2] < z)
            rise(home[2]);
        pull(before);
        if (!accel.isEmpty())
            out += accel + "\n";
        if (last && !fan.isEmpty())
            out += "M106 S0\n";
        out += "G1 F" + num(feed, 3) + "\n" + type + "\n";
        if (!wide.isEmpty())
            out += wide + "\n";
        out += "; Lamina Glattzug Ende\n";
    };

    const char *p = in.constData(), *end = p + in.size();
    while (p < end) {
        const char *q = static_cast<const char *>(memchr(p, '\n', size_t(end - p)));
        if (!q)
            q = end;
        const std::string_view raw(p, size_t(q - p));
        std::string_view l = raw;
        if (!l.empty() && l.back() == '\r')
            l.remove_suffix(1);
        p = q + 1;
        const QByteArray text(l.data(), qsizetype(l.size()));
        if (starts(l, ";LAYER_CHANGE")) {
            begun = true;
        } else if (starts(l, "; AFTER_LAYER_CHANGE") || starts(l, ";AFTER_LAYER_CHANGE")) {
            printedTop = top; // hier ist die Schicht darunter fertig und kein Teil mehr "offen"
            if (!over)
                sweep(false);
        } else if (starts(l, "; filament end gcode") && begun && !over) {
            over = true;
            printedTop = top;
            sweep(true);
        } else if (starts(l, ";TYPE:")) {
            custom = l == ";TYPE:Custom";
            type = text;
        } else if (starts(l, ";WIDTH:")) {
            width = number(l.substr(7));
            wide = text;
        } else if (starts(l, "EXCLUDE_OBJECT_START NAME=")) {
            const auto name = text.mid(26).trimmed();
            auto k = names.indexOf(name);
            if (k < 0 && names.size() < 255) {
                k = names.size();
                names << name;
            }
            owner = quint8(qMax<qsizetype>(0, k));
        } else if (starts(l, "EXCLUDE_OBJECT_END")) {
            owner = 0;
        } else if (starts(l, "SET_VELOCITY_LIMIT ACCEL=") || starts(l, "M204 ")) {
            accel = text;
        } else if (starts(l, "M106 S") && number(l.substr(6)) > 0) {
            fan = text;
        } else if (starts(l, "M83")) {
            relative = true;
        } else if (starts(l, "M82")) {
            relative = false;
        } else if (starts(l, "M73 ")) {
            marks.append({out.size(), text.size(), r.seconds});
        } else if (starts(l, "G1 ") || starts(l, "G0 ")) {
            double nx = x, ny = y, nz = z, de = 0;
            const auto code = l.substr(0, l.find(';'));
            for (size_t i = 2; i < code.size(); ++i) {
                if (code[i - 1] != ' ')
                    continue;
                const auto v = number(code.substr(i + 1, code.find(' ', i) - i - 1));
                switch (code[i]) {
                case 'X': nx = v; break;
                case 'Y': ny = v; break;
                case 'Z': nz = v; break;
                case 'E': de = v; break;
                case 'F': feed = v; break;
                }
            }
            if (begun && !over) {
                const bool moves = nx != x || ny != y;
                if (de > 0 && moves && !custom) {
                    work.deposit(x, y, z, nx, ny, nz, width, owner);
                    top = qMax(top, qMax(z, nz));
                } else if (de != 0) {
                    held = qMax(0., held - de);
                }
            }
            x = nx; y = ny; z = nz;
        }
        out.append(text);
        if (p <= end)
            out += '\n';
    }
    if (!relative || r.strokes == 0) // Lamina druckt immer mit relativem E
        return in;

    // Restzeiten und Gesamtzeit um die Glattzuege verlaengern.
    for (auto it = marks.rbegin(); it != marks.rend(); ++it) {
        const auto line = out.mid(it->at, it->length);
        const auto k = line.indexOf(" R");
        if (k < 0)
            continue;
        out.replace(it->at + k + 2, line.size() - k - 2,
                    QByteArray::number(int(number({line.constData() + k + 2, size_t(line.size() - k - 2)}) + (r.seconds - it->done) / 60)));
    }
    for (const QByteArray key : {QByteArray("; estimated printing time (normal mode) = "), QByteArray("; estimated printing time (silent mode) = "),
                                 QByteArray("; total estimated time: "), QByteArray("; model printing time: ")}) {
        const auto k = out.indexOf(key);
        if (k < 0)
            continue;
        const auto from = k + key.size();
        auto to = out.indexOf('\n', from);
        if (const auto semi = out.indexOf(';', from); semi >= 0 && semi < to)
            to = semi;
        double t = 0;
        for (const auto &w : out.mid(from, to - from).simplified().split(' ')) {
            const char u = w.isEmpty() ? 's' : w.back();
            t += w.chopped(w.isEmpty() ? 0 : 1).toDouble() * (u == 'd' ? 86400 : u == 'h' ? 3600 : u == 'm' ? 60 : 1);
        }
        out.replace(from, to - from, duration(t + r.seconds));
    }
    r.area = work.area;
    r.blocked = work.blocked;
    if (report)
        *report = r;
    return out;
}
