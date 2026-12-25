#include "Analysis.h"

#include <array>
#include <QHash>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <tuple>

namespace {
struct Key {
    qint32 x, y, z;
    bool operator==(const Key &) const = default;
    bool operator<(const Key &o) const { return std::tie(x, y, z) < std::tie(o.x, o.y, o.z); }
};
size_t qHash(const Key &k, size_t seed = 0) { return qHashMulti(seed, k.x, k.y, k.z); }
}

Analysis Analysis::of(const Mesh &m, const QMatrix4x4 &t)
{
    Analysis r;
    QVector3D lo, hi;
    m.bounds(&lo, &hi, t);
    r.height = hi.z() - lo.z();
    double vol = 0;
    for (qsizetype i = 0; i + 2 < m.v.size(); i += 3) {
        const auto a = t.map(m.v[i]), b = t.map(m.v[i + 1]), c = t.map(m.v[i + 2]);
        const auto n = QVector3D::crossProduct(b - a, c - a);
        const double len = n.length();
        vol += QVector3D::dotProduct(a - lo, QVector3D::crossProduct(b - lo, c - lo)) / 6;
        if (len < 1e-12)
            continue;
        const double nz = n.z() / len, low = qMin(a.z(), qMin(b.z(), c.z())) - lo.z(),
                     high = qMax(a.z(), qMax(b.z(), c.z())) - lo.z();
        if (nz < -.999 && high < .05)
            r.contact += len / 2;
        else if (nz < -.72 && low > .25)
            r.overhang += len / 2;
    }
    r.volume = qAbs(vol);
    // Jede Kante muss gleich oft vorwaerts wie rueckwaerts vorkommen.
    QHash<QPair<Key, Key>, int> edges;
    edges.reserve(m.v.size());
    const auto key = [](const QVector3D &p) { return Key{qRound(p.x() * 2000), qRound(p.y() * 2000), qRound(p.z() * 2000)}; };
    for (qsizetype i = 0; i + 2 < m.v.size(); i += 3)
        for (int k = 0; k < 3; ++k) {
            const auto a = key(m.v[i + k]), b = key(m.v[i + (k + 1) % 3]);
            if (a == b)
                continue;
            edges[a < b ? qMakePair(a, b) : qMakePair(b, a)] += a < b ? 1 : -1;
        }
    for (int n : edges)
        r.openEdges += qAbs(n);
    return r;
}

QQuaternion Analysis::bestPose(const Mesh &m)
{
    // Kandidaten: Achsen und die Richtungen der groessten Flaechen.
    QHash<Key, double> faces;
    struct Face { QVector3D n; float area; QVector3D a, b, c; };
    QVector<Face> tri;
    const qsizetype step = qMax<qsizetype>(1, m.triangles() / 40000);
    for (qsizetype k = 0; k < m.triangles(); k += step) {
        const auto &a = m.v[k * 3], &b = m.v[k * 3 + 1], &c = m.v[k * 3 + 2];
        auto n = QVector3D::crossProduct(b - a, c - a);
        const float len = n.length();
        if (len < 1e-12f)
            continue;
        n /= len;
        tri.append({n, len / 2, a, b, c});
        faces[{qRound(n.x() * 20), qRound(n.y() * 20), qRound(n.z() * 20)}] += len / 2;
    }
    QVector<QPair<double, QVector3D>> top;
    for (auto it = faces.begin(); it != faces.end(); ++it)
        top.append({it.value(), QVector3D(it.key().x, it.key().y, it.key().z).normalized()});
    std::sort(top.begin(), top.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QVector<QVector3D> dirs{{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (qsizetype i = 0; i < qMin<qsizetype>(24, top.size()); ++i)
        dirs << top[i].second;
    double best = 1e300;
    QVector3D down(0, 0, -1);
    for (const auto &d : dirs) {
        float floor = -1e30f, roof = 1e30f;
        for (const auto &f : tri)
            for (const auto &p : {f.a, f.b, f.c}) {
                floor = qMax(floor, QVector3D::dotProduct(p, d));
                roof = qMin(roof, QVector3D::dotProduct(p, d));
            }
        double hang = 0, flat = 0;
        for (const auto &f : tri) {
            const float nd = QVector3D::dotProduct(f.n, d);
            const float low = qMax(QVector3D::dotProduct(f.a, d), qMax(QVector3D::dotProduct(f.b, d), QVector3D::dotProduct(f.c, d)));
            if (nd > .995f && floor - low < .1f)
                flat += f.area;
            else if (nd > .72f && floor - low > .25f)
                hang += f.area;
        }
        const double h = floor - roof;
        const double score = hang * step * 1.0 + h * 6 - qMin(flat * step, 2500.) * .25 + (flat * step < 25 ? 600 : 0);
        if (score < best - 1e-6) {
            best = score;
            down = d;
        }
    }
    return QQuaternion::rotationTo(down, {0, 0, -1});
}

double Analysis::thinnest(const Mesh &m, const QMatrix4x4 &t)
{
    QVector<QVector3D> v;
    v.reserve(m.v.size());
    double area = 0;
    for (const auto &p : m.v)
        v << t.map(p);
    for (qsizetype i = 0; i + 2 < v.size(); i += 3)
        area += QVector3D::crossProduct(v[i + 1] - v[i], v[i + 2] - v[i]).length();
    // Strahlen nach innen, gleichmaessig ueber die Flaeche verteilt.
    const qsizetype rays = qBound(qsizetype(24), qsizetype(60'000'000) / qMax(qsizetype(1), m.triangles()), qsizetype(300));
    QVector<float> depth;
    double walked = 0, next = area / rays / 2;
    for (qsizetype i = 0; i + 2 < v.size(); i += 3) {
        const auto cross = QVector3D::crossProduct(v[i + 1] - v[i], v[i + 2] - v[i]);
        walked += cross.length();
        if (walked < next)
            continue;
        while (next <= walked)
            next += area / rays;
        const auto dir = -cross.normalized();
        const auto from = v[i] * .4f + v[i + 1] * .33f + v[i + 2] * .27f + dir * .01f;
        float best = 1e9f;
        for (qsizetype k = 0; k + 2 < v.size(); k += 3) {
            const auto e1 = v[k + 1] - v[k], e2 = v[k + 2] - v[k], h = QVector3D::crossProduct(dir, e2);
            const float det = QVector3D::dotProduct(e1, h);
            if (k == i || qAbs(det) < 1e-9f)
                continue;
            const auto s = from - v[k];
            const float u = QVector3D::dotProduct(s, h) / det;
            if (u < 0 || u > 1)
                continue;
            const auto q = QVector3D::crossProduct(s, e1);
            const float w = QVector3D::dotProduct(dir, q) / det, d = QVector3D::dotProduct(e2, q) / det;
            if (w >= 0 && u + w <= 1 && d > 0 && d < best)
                best = d;
        }
        if (best < 1e9f)
            depth << best;
    }
    if (depth.size() < 8)
        return 0;
    std::sort(depth.begin(), depth.end());
    return depth[depth.size() / 20]; // einzelne spitze Kanten zaehlen nicht
}

QVector<double> Analysis::layerHeights(const Mesh &m, double first, double layer, double least, double easy)
{
    constexpr double Step = .1;
    constexpr int Classes = 12;
    QVector3D lo, hi;
    m.bounds(&lo, &hi);
    const int n = int((hi.z() - lo.z()) / Step) + 1;
    if (n < 5 || layer <= least + .01)
        return {};
    // Je Hoehe: wie viel Flaeche braucht welche Schichthoehe?
    QVector<std::array<float, Classes>> need(n, std::array<float, Classes>{});
    const double flat = std::cos(qDegreesToRadians(easy));
    for (qsizetype i = 0; i + 2 < m.v.size(); i += 3) {
        const auto c = QVector3D::crossProduct(m.v[i + 1] - m.v[i], m.v[i + 2] - m.v[i]);
        const double area = c.length() / 2;
        if (area < 1e-6)
            continue;
        const double nz = std::abs(c.z()) / (2 * area);
        if (nz > flat || nz < .26) // zu flach oder fast senkrecht
            continue;
        const double want = qBound(least, layer * .45 / nz, layer);
        const int k = qBound(0, int((want - least) / (layer - least) * Classes), Classes - 1);
        const auto [a, b] = std::minmax({m.v[i].z(), m.v[i + 1].z(), m.v[i + 2].z()});
        const int from = qBound(0, int((a - lo.z()) / Step), n - 1), to = qBound(from, int((b - lo.z()) / Step), n - 1);
        for (int j = from; j <= to; ++j)
            need[j][k] += float(area / (to - from + 1));
    }
    QVector<double> h(n, layer);
    bool any = false;
    for (int j = 0; j < n; ++j) {
        double sum = 0;
        for (int k = 0; k < Classes - 1; ++k)
            if ((sum += need[j][k]) > .4) { // einzelne kleine Fasen zaehlen nicht
                h[j] = least + (layer - least) * (k + .5) / Classes;
                any = true;
                break;
            }
    }
    if (!any)
        return {};
    // Schichthoehen sollen sanft wechseln, sonst sieht man den Wechsel.
    constexpr double Change = .006; // mm je Raster
    for (int j = 1; j < n; ++j)
        h[j] = qMin(h[j], h[j - 1] + Change);
    for (int j = n - 2; j >= 0; --j)
        h[j] = qMin(h[j], h[j + 1] + Change);
    QVector<double> out{0, first, first, first};
    for (int j = 0; j < n; ++j) {
        const double z = (j + .5) * Step;
        if (z > first + .01)
            out << z << h[j];
    }
    // Die Engine nimmt das Profil nur, wenn es genau an der Oberkante endet.
    while (out[out.size() - 2] > hi.z() - lo.z() - .001)
        out.resize(out.size() - 2);
    out << double(hi.z()) - lo.z() << h.last();
    return out;
}
