#include "Shape.h"

#include <QFont>
#include <QHash>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <tuple>

namespace {
double cross(const QPointF &a, const QPointF &b, const QPointF &c)
{
    return (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x());
}

double area(const QPolygonF &p)
{
    double a = 0;
    for (qsizetype i = 0, j = p.size() - 1; i < p.size(); j = i++)
        a += p[j].x() * p[i].y() - p[i].x() * p[j].y();
    return a / 2;
}

QPolygonF clean(QPolygonF p)
{
    if (p.size() > 1 && p.first() == p.last())
        p.removeLast();
    QPolygonF o;
    for (const auto &q : p)
        if (o.isEmpty() || QLineF(o.last(), q).length() > 1e-5)
            o << q;
    while (o.size() > 1 && QLineF(o.first(), o.last()).length() <= 1e-5)
        o.removeLast();
    return o;
}

// Punkt knapp innerhalb der Kontur. Eckpunkte taugen nicht, wenn Konturen sich beruehren.
QPointF within(const QPolygonF &p)
{
    qsizetype k = 0;
    const auto len = [&](qsizetype i) { return QLineF(p[i], p[(i + 1) % p.size()]).length(); };
    for (qsizetype i = 1; i < p.size(); ++i)
        if (len(i) > len(k))
            k = i;
    const auto a = p[k], d = p[(k + 1) % p.size()] - a;
    const double s = (area(p) > 0 ? 1e-3 : -1e-3) / qMax(1e-9, len(k));
    return a + d * .47 + QPointF(-d.y(), d.x()) * s;
}

bool inside(const QPointF &p, const QPointF &a, const QPointF &b, const QPointF &c)
{
    return cross(a, b, p) >= 0 && cross(b, c, p) >= 0 && cross(c, a, p) >= 0;
}

// Haengt ein Loch ueber die naechste sichtbare Ecke an die Aussenkontur.
void bridge(QPolygonF &outer, const QPolygonF &hole)
{
    qsizetype h = 0;
    for (qsizetype i = 1; i < hole.size(); ++i)
        if (hole[i].x() > hole[h].x())
            h = i;
    const QPointF m = hole[h];
    double best = 1e300;
    qsizetype at = -1;
    QPointF hit;
    for (qsizetype i = 0, n = outer.size(); i < n; ++i) {
        const auto a = outer[i], b = outer[(i + 1) % n];
        if (a.y() > m.y() || b.y() < m.y() || a.y() == b.y())
            continue; // nur Kanten, die rechts vom Loch nach oben laufen
        const double x = a.x() + (m.y() - a.y()) * (b.x() - a.x()) / (b.y() - a.y());
        if (x >= m.x() - 1e-9 && x < best) {
            best = x;
            at = a.x() > b.x() ? i : (i + 1) % n;
            hit = {x, m.y()};
        }
    }
    if (at < 0)
        return;
    // Eine Ecke im Dreieck zwischen Loch, Treffer und Kante liegt naeher.
    const QPointF p = outer[at];
    double tan = 1e300;
    const auto a = m.y() < p.y() ? hit : p, c = m.y() < p.y() ? p : hit;
    for (qsizetype i = 0, n = m.y() == p.y() ? 0 : outer.size(); i < n; ++i) {
        const auto q = outer[i];
        if (q == p || q.x() < m.x() || !inside(q, m, a, c))
            continue;
        const double t = qAbs(q.y() - m.y()) / qMax(1e-12, q.x() - m.x());
        const auto prev = outer[(i + n - 1) % n], next = outer[(i + 1) % n];
        const bool reflex = cross(prev, q, next) < 0;
        if (reflex && (t < tan || (t == tan && q.x() < outer[at].x()))) {
            tan = t;
            at = i;
        }
    }
    // Nach frueheren Bruecken gibt es Ecken doppelt. Die nehmen, die zum Loch hin offen ist.
    const QPointF corner = outer[at];
    for (qsizetype i = 0, n = outer.size(); i < n; ++i) {
        if (outer[i] != corner)
            continue;
        const auto prev = outer[(i + n - 1) % n], next = outer[(i + 1) % n];
        const bool open = cross(prev, corner, next) >= 0
            ? cross(corner, m, prev) > 0 && cross(m, corner, next) > 0
            : !(cross(corner, m, next) >= 0 && cross(m, corner, prev) >= 0);
        if (open) {
            at = i;
            break;
        }
    }
    QPolygonF out = outer.mid(0, at + 1);
    for (qsizetype i = 0; i <= hole.size(); ++i)
        out << hole[(h + i) % hole.size()];
    out << outer.mid(at);
    outer = out;
}

void clipEars(const QPolygonF &p, QVector<QPointF> *out)
{
    QVector<int> idx(p.size());
    for (int i = 0; i < idx.size(); ++i)
        idx[i] = i;
    qsizetype i = 0, misses = 0;
    while (idx.size() > 3) {
        const qsizetype n = idx.size();
        i %= n;
        const auto &a = p[idx[(i + n - 1) % n]], &b = p[idx[i]], &c = p[idx[(i + 1) % n]];
        const double k = cross(a, b, c);
        bool ear = k > 0;
        if (k == 0) { // gerade Ecke, faellt ohne Dreieck weg, sobald es sonst klemmt
            ear = misses > n;
        }
        if (ear && k > 0 && misses <= 2 * n)
            for (int j : idx) {
                const auto &q = p[j];
                if (q != a && q != b && q != c && inside(q, a, b, c)) {
                    ear = false;
                    break;
                }
            }
        if (ear) {
            // Auch flache Dreiecke behalten, sonst passen die Kanten nicht mehr zu den Waenden.
            *out << a << b << c;
            idx.removeAt(i);
            misses = 0;
        } else {
            ++i;
            if (++misses > 3 * n)
                return; // verknotet: Rest offen lassen, die Engine repariert
        }
    }
    if (idx.size() == 3)
        *out << p[idx[0]] << p[idx[1]] << p[idx[2]];
}

void tri(Mesh &m, const QVector3D &a, const QVector3D &b, const QVector3D &c) { m.v << a << b << c; }

// Rotationskoerper aus einem Profil (Radius, Hoehe) von unten nach oben.
Mesh lathe(const QString &name, const QVector<QPointF> &profile, int n)
{
    Mesh m{name, {}};
    const auto at = [&](const QPointF &q, int i) {
        const double w = 2 * M_PI * (i % n) / n;
        return QVector3D(float(q.x() * qCos(w)), float(q.x() * qSin(w)), float(q.y()));
    };
    for (qsizetype k = 0; k + 1 < profile.size(); ++k)
        for (int i = 0; i < n; ++i) {
            const auto a = at(profile[k], i), b = at(profile[k], i + 1), c = at(profile[k + 1], i + 1), d = at(profile[k + 1], i);
            if (profile[k].x() > 0)
                tri(m, a, b, c);
            if (profile[k + 1].x() > 0)
                tri(m, a, c, d);
        }
    return m;
}
}

QVector<QPointF> Shape::triangulate(const QVector<QPolygonF> &contours)
{
    struct Loop { QPolygonF p; double a; int depth = 0; };
    QVector<Loop> loops;
    for (const auto &c : contours) {
        const auto p = clean(c);
        const double a = p.size() > 2 ? area(p) : 0;
        if (qAbs(a) > 1e-6)
            loops.append({p, a});
    }
    std::sort(loops.begin(), loops.end(), [](const Loop &x, const Loop &y) { return qAbs(x.a) > qAbs(y.a); });
    QVector<int> parent(loops.size(), -1);
    for (int i = 0; i < loops.size(); ++i)
        for (int j = i - 1; j >= 0; --j)
            if (loops[j].p.containsPoint(within(loops[i].p), Qt::OddEvenFill)) {
                parent[i] = j; // die kleinste umschliessende Kontur
                loops[i].depth = loops[j].depth + 1;
                break;
            }
    QVector<QPointF> out;
    for (int i = 0; i < loops.size(); ++i) {
        if (loops[i].depth % 2)
            continue;
        QPolygonF outer = loops[i].p;
        if (loops[i].a < 0)
            std::reverse(outer.begin(), outer.end());
        QVector<QPolygonF> holes;
        for (int j = i + 1; j < loops.size(); ++j)
            if (parent[j] == i) {
                holes << loops[j].p;
                if (loops[j].a > 0)
                    std::reverse(holes.last().begin(), holes.last().end());
            }
        const auto right = [](const QPolygonF &p) { return p.boundingRect().right(); };
        std::sort(holes.begin(), holes.end(), [&](const QPolygonF &a, const QPolygonF &b) { return right(a) > right(b); });
        for (const auto &h : holes)
            bridge(outer, h);
        clipEars(outer, &out);
    }
    return out;
}

namespace {
QVector<QPolygonF> outlines(const QPainterPath &path)
{
    QVector<QPolygonF> loops;
    for (const auto &p : path.simplified().toSubpathPolygons())
        if (auto c = clean(p); c.size() > 2)
            loops << c;
    return loops;
}

void cap(Mesh &m, const QVector<QPolygonF> &loops, float z, bool up)
{
    const auto t = Shape::triangulate(loops);
    const auto at = [z](const QPointF &p) { return QVector3D(float(p.x()), float(p.y()), z); };
    for (qsizetype i = 0; i + 2 < t.size(); i += 3)
        up ? tri(m, at(t[i]), at(t[i + 1]), at(t[i + 2])) : tri(m, at(t[i]), at(t[i + 2]), at(t[i + 1]));
}

void walls(Mesh &m, const QVector<QPolygonF> &loops, float z0, float z1)
{
    const auto at = [](const QPointF &p, float z) { return QVector3D(float(p.x()), float(p.y()), z); };
    for (int k = 0; k < loops.size(); ++k) {
        const auto &p = loops[k];
        int depth = 0;
        for (int j = 0; j < loops.size(); ++j)
            depth += j != k && loops[j].containsPoint(within(p), Qt::OddEvenFill);
        const bool flip = (area(p) > 0) == (depth % 2 == 1);
        for (qsizetype i = 0; i < p.size(); ++i) {
            auto a = p[i], b = p[(i + 1) % p.size()];
            if (flip)
                std::swap(a, b);
            tri(m, at(a, z0), at(b, z0), at(b, z1));
            tri(m, at(a, z0), at(b, z1), at(a, z1));
        }
    }
}
}

Mesh Shape::extrude(const QPainterPath &path, float z0, float z1)
{
    Mesh m;
    const auto loops = outlines(path);
    cap(m, loops, z0, false);
    cap(m, loops, z1, true);
    walls(m, loops, z0, z1);
    return m;
}

Mesh Shape::cylinder(float d, float h) { return lathe("Zylinder", {{0, 0}, {d / 2, 0}, {d / 2, h}, {0, h}}, 96); }
Mesh Shape::cone(float d, float h) { return lathe("Kegel", {{0, 0}, {d / 2, 0}, {0, h}}, 96); }

Mesh Shape::ring(float outer, float inner, float h)
{
    QPainterPath p;
    p.setFillRule(Qt::OddEvenFill);
    for (const float d : {outer, inner}) {
        QPolygonF c;
        for (int i = 0; i <= 96; ++i)
            c << QPointF(d / 2 * qCos(2 * M_PI * (i % 96) / 96), d / 2 * qSin(2 * M_PI * (i % 96) / 96));
        p.addPolygon(c);
    }
    auto m = extrude(p, 0, h);
    m.name = "Ring";
    return m;
}

Mesh Shape::ball(float d)
{
    QVector<QPointF> p{{0, 0}};
    const double r = d / 2, low = -.94; // Standflaeche
    for (int i = 0; i <= 40; ++i) {
        const double w = std::asin(low) + (M_PI / 2 - std::asin(low)) * i / 40;
        p << QPointF(i == 40 ? 0 : r * qCos(w), r * (qSin(w) - low));
    }
    return lathe("Kugel", p, 96);
}

Mesh Shape::ramp(float pitch, int count)
{
    const float base = 1.2f, y1 = 20, y2 = 34, z1 = base + y1 * float(qTan(qDegreesToRadians(10.))),
                z2 = z1 + (y2 - y1) * float(qTan(qDegreesToRadians(22.)));
    Mesh m = Mesh::box("Schrägen-Test", pitch * float(count), y2, base);
    const QVector<QPair<float, float>> line{{0, 0}, {y2, 0}, {y2, z2}, {y1, z1}, {0, base}};
    for (int k = 0; k < count; ++k) {
        const float a = pitch * float(k) + 1, b = pitch * float(k + 1) - 1;
        const auto p = [&](int i, float x) { return QVector3D(x, line[i % 5].first, line[i % 5].second); };
        for (int i = 0; i < 5; ++i)
            m.v << p(i, a) << p(i + 1, a) << p(i + 1, b) << p(i, a) << p(i + 1, b) << p(i, b);
        for (int i = 1; i < 4; ++i)
            m.v << p(0, a) << p(i + 1, a) << p(i, a) << p(0, b) << p(i, b) << p(i + 1, b);
    }
    return m;
}

Mesh Shape::hook(float s)
{
    QPainterPath line;
    line.arcMoveTo(0, 0, s * .5, s * .5, -30);
    line.arcTo(0, 0, s * .5, s * .5, -30, 210);
    line.arcTo(s * -.5, 0, s * .5, s * .5, 0, -210);
    QPainterPathStroker pen;
    pen.setWidth(s * .13);
    pen.setCapStyle(Qt::RoundCap);
    pen.setCurveThreshold(.02);
    auto m = extrude(pen.createStroke(line), 0, s * .13f);
    m.name = "S-Haken";
    return m;
}

Mesh Shape::sign(const QString &text, float letter, float base, float relief, bool loop)
{
    QFont f("Bricolage Grotesque");
    f.setPixelSize(200);
    f.setWeight(QFont::ExtraBold);
    QPainterPath raw;
    raw.setFillRule(Qt::WindingFill); // die Buchstaben bestehen aus ueberlappenden Teilen
    raw.addText(0, 0, f, text.simplified().left(24));
    const double k = letter / 145.; // Versalhoehe der Schrift
    QTransform t;
    t.scale(k, -k);
    auto letters = t.map(raw.simplified());
    const auto r = letters.boundingRect();
    if (r.isEmpty())
        return {};
    letters.translate(-r.x(), -r.y());
    const double pad = letter * .45, w = r.width() + 2 * pad, h = r.height() + 2 * pad, eye = loop ? letter * .8 : 0;
    letters.translate(pad + eye, pad);
    QPainterPath plate;
    plate.setFillRule(Qt::OddEvenFill);
    plate.addRoundedRect(QRectF(0, 0, w + eye, h), qMin(h / 2, letter * .5), qMin(h / 2, letter * .5));
    if (loop)
        plate.addEllipse(QPointF(eye * .75, h / 2), letter * .24, letter * .24);
    // Die Oberseite der Platte bekommt die Schrift als Aussparung, damit alles ein Koerper ist.
    const auto board = outlines(plate), type = outlines(letters);
    Mesh m;
    cap(m, board, 0, false);
    walls(m, board, 0, base);
    cap(m, board + type, base, true);
    walls(m, type, base, base + relief);
    cap(m, type, base + relief, true);
    m.name = text.simplified().left(24);
    return m;
}

Mesh Shape::mirrored(const Mesh &m, int axis)
{
    Mesh o = m;
    for (qsizetype i = 0; i + 2 < o.v.size(); i += 3) {
        for (int k = 0; k < 3; ++k)
            o.v[i + k][axis] = -o.v[i + k][axis];
        std::swap(o.v[i + 1], o.v[i + 2]);
    }
    return o;
}

Shape::Halves Shape::cut(const Mesh &src, const QMatrix4x4 &t, float z)
{
    Halves out;
    out.lower.name = src.name + " unten";
    out.upper.name = src.name + " oben";
    QVector<QVector3D> v(src.v.size());
    for (qsizetype i = 0; i < v.size(); ++i)
        v[i] = t.map(src.v[i]);
    // Ecken genau auf der Ebene machen nur Aerger, deshalb minimal ausweichen.
    for (bool again = true; again;) {
        again = false;
        for (const auto &p : v)
            if (qAbs(p.z() - z) < 5e-5f) {
                z += 2e-4f;
                again = true;
                break;
            }
    }
    struct Edge { QPointF a, b; };
    QVector<Edge> edges;
    const bool painted = src.paint.size() == src.triangles();
    const auto on = [z](const QVector3D &a, const QVector3D &b) {
        // Reihenfolge festlegen, damit beide Nachbardreiecke denselben Punkt bekommen.
        const bool swap = std::tuple(a.x(), a.y(), a.z()) > std::tuple(b.x(), b.y(), b.z());
        const auto &p = swap ? b : a, &q = swap ? a : b;
        const float k = (z - p.z()) / (q.z() - p.z());
        return QVector3D(p.x() + (q.x() - p.x()) * k, p.y() + (q.y() - p.y()) * k, z);
    };
    for (qsizetype i = 0; i + 2 < v.size(); i += 3) {
        const int up = (v[i].z() > z) + (v[i + 1].z() > z) + (v[i + 2].z() > z);
        if (up == 0 || up == 3) {
            auto &side = up ? out.upper : out.lower;
            side.v << v[i] << v[i + 1] << v[i + 2];
            if (painted)
                side.paint << src.paint[i / 3];
            continue;
        }
        // Die einzelne Ecke nach vorn drehen.
        qsizetype s = 0;
        while ((v[i + s].z() > z) != (up == 1))
            ++s;
        const auto a = v[i + s], b = v[i + (s + 1) % 3], c = v[i + (s + 2) % 3], ab = on(a, b), ac = on(a, c);
        auto &one = up == 1 ? out.upper : out.lower, &two = up == 1 ? out.lower : out.upper;
        one.v << a << ab << ac;
        two.v << ab << b << c << ab << c << ac;
        if (painted) {
            const auto c = src.paint[i / 3];
            one.paint << c;
            two.paint << c << c;
        }
        edges.append({ab.toPointF(), ac.toPointF()});
    }
    // Schnittkanten zu geschlossenen Zuegen verketten.
    const auto key = [](const QPointF &p) { return qMakePair(qRound64(p.x() * 2000), qRound64(p.y() * 2000)); };
    QMultiHash<QPair<qint64, qint64>, int> at;
    for (int i = 0; i < edges.size(); ++i) {
        at.insert(key(edges[i].a), i);
        at.insert(key(edges[i].b), i);
    }
    QVector<bool> used(edges.size(), false);
    QVector<QPolygonF> loops;
    for (int i = 0; i < edges.size(); ++i) {
        if (used[i])
            continue;
        used[i] = true;
        QPolygonF p{edges[i].a, edges[i].b};
        for (bool more = true; more && key(p.last()) != key(p.first());) {
            more = false;
            const auto k = key(p.last());
            for (auto it = at.constFind(k); it != at.cend() && it.key() == k; ++it) {
                if (used[*it])
                    continue;
                used[*it] = true;
                p << (key(edges[*it].a) == k ? edges[*it].b : edges[*it].a);
                more = true;
                break;
            }
        }
        if (p.size() > 3)
            loops << p;
    }
    const auto caps = triangulate(loops);
    for (qsizetype i = 0; i + 2 < caps.size(); i += 3) {
        const QVector3D a(float(caps[i].x()), float(caps[i].y()), z), b(float(caps[i + 1].x()), float(caps[i + 1].y()), z),
            c(float(caps[i + 2].x()), float(caps[i + 2].y()), z);
        out.lower.v << a << b << c;
        out.upper.v << a << c << b;
    }
    if (painted) // Schnittflaechen haben die Farbe des Teils
        for (auto *h : {&out.lower, &out.upper})
            h->paint.resize(h->triangles(), 0);
    return out;
}
