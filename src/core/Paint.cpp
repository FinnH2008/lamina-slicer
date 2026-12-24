#include "Paint.h"

#include <QHash>
#include <QSet>
#include <QtMath>
#include <cstring>

namespace {
struct Key {
    quint32 x, y, z;
    bool operator==(const Key &) const = default;
};
size_t qHash(const Key &k, size_t seed = 0) { return qHashMulti(seed, k.x, k.y, k.z); }

Key key(const QVector3D &p)
{
    const float f[3] = {p.x() + 0.f, p.y() + 0.f, p.z() + 0.f}; // macht aus -0 eine 0
    Key k;
    std::memcpy(&k, f, sizeof k);
    return k;
}

QVector3D mid(const QVector3D &a, const QVector3D &b) { return (a + b) * .5f; }

// Quadrat des Abstands zweier Strecken
float gap(const QVector3D &p1, const QVector3D &q1, const QVector3D &p2, const QVector3D &q2)
{
    const auto d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const float a = d1.lengthSquared(), e = d2.lengthSquared(), f = QVector3D::dotProduct(d2, r);
    float s = 0, t = 0;
    if (a <= 1e-12f) {
        t = e <= 1e-12f ? 0 : qBound(0.f, f / e, 1.f);
    } else {
        const float c = QVector3D::dotProduct(d1, r);
        if (e <= 1e-12f) {
            s = qBound(0.f, -c / a, 1.f);
        } else {
            const float b = QVector3D::dotProduct(d1, d2), den = a * e - b * b;
            s = den > 1e-12f ? qBound(0.f, (b * f - c * e) / den, 1.f) : 0;
            t = (b * s + f) / e;
            if (t < 0) {
                t = 0;
                s = qBound(0.f, -c / a, 1.f);
            } else if (t > 1) {
                t = 1;
                s = qBound(0.f, (b - c) / a, 1.f);
            }
        }
    }
    return (p1 + d1 * s - p2 - d2 * t).lengthSquared();
}

// Naechster Punkt eines Dreiecks, als Abstandsquadrat
float reach(const QVector3D &p, const QVector3D *t)
{
    const auto n = QVector3D::crossProduct(t[1] - t[0], t[2] - t[0]);
    const float nn = n.lengthSquared();
    if (nn > 1e-20f) {
        bool in = true;
        for (int k = 0; k < 3; ++k)
            in &= QVector3D::dotProduct(QVector3D::crossProduct(t[(k + 1) % 3] - t[k], p - t[k]), n) >= 0;
        if (in) {
            const float d = QVector3D::dotProduct(p - t[0], n);
            return d * d / nn;
        }
    }
    return qMin(gap(p, p, t[0], t[1]), qMin(gap(p, p, t[1], t[2]), gap(p, p, t[2], t[0])));
}

QVector3D normalOf(const QVector3D *t) { return QVector3D::crossProduct(t[1] - t[0], t[2] - t[0]).normalized(); }
}

void Paint::refine(Mesh *m, const std::function<bool(const QVector3D &, const QVector3D &)> &split)
{
    constexpr qsizetype Most = 4'000'000;
    if (m->paint.size() != m->triangles())
        m->paint.fill(0, m->triangles());
    for (int pass = 0; pass < 24 && m->triangles() < Most; ++pass) {
        QVector<QVector3D> v;
        QVector<quint8> c;
        bool any = false;
        const auto keep = [&](qsizetype from, qsizetype to) {
            v.append(m->v.sliced(from * 3, (to - from) * 3));
            c.append(m->paint.sliced(from, to - from));
        };
        qsizetype copied = 0;
        for (qsizetype i = 0; i < m->triangles(); ++i) {
            const QVector3D *t = m->v.constData() + i * 3;
            const bool s[3] = {split(t[0], t[1]), split(t[1], t[2]), split(t[2], t[0])};
            const int n = s[0] + s[1] + s[2];
            if (!n)
                continue;
            any = true;
            keep(copied, i);
            copied = i + 1;
            const auto put = [&](const QVector3D &a, const QVector3D &b, const QVector3D &d) {
                v << a << b << d;
                c << m->paint.at(i);
            };
            if (n == 3) {
                const auto x = mid(t[0], t[1]), y = mid(t[1], t[2]), z = mid(t[2], t[0]);
                put(t[0], x, z);
                put(x, t[1], y);
                put(y, t[2], z);
                put(x, y, z);
                continue;
            }
            // Drehen: bei einer Teilung liegt sie auf ab, bei zweien bleibt ca ganz.
            int r = 0;
            while (n == 1 ? !s[r] : s[(r + 2) % 3])
                ++r;
            const auto a = t[r], b = t[(r + 1) % 3], d = t[(r + 2) % 3], x = mid(a, b);
            if (n == 1) {
                put(a, x, d);
                put(x, b, d);
            } else {
                const auto y = mid(b, d);
                put(x, b, y);
                put(a, x, y);
                put(a, y, d);
            }
        }
        if (!any)
            return;
        keep(copied, m->triangles());
        m->v = v;
        m->paint = c;
    }
}

bool Paint::brush(Mesh *m, const QVector3D &a, const QVector3D &b, const QVector3D &normal, float radius, float detail, quint8 value)
{
    const float r2 = radius * radius, d2 = detail * detail;
    // Ausserhalb des Kastens um den Strich muss nichts gerechnet werden.
    const QVector3D pad(radius, radius, radius);
    const QVector3D lo = QVector3D(qMin(a.x(), b.x()), qMin(a.y(), b.y()), qMin(a.z(), b.z())) - pad;
    const QVector3D hi = QVector3D(qMax(a.x(), b.x()), qMax(a.y(), b.y()), qMax(a.z(), b.z())) + pad;
    // Grosse Dreiecke koennen den Pinsel umschliessen, ohne dass eine Kante ihn trifft.
    // Dann wird erst dieses Dreieck geteilt, ueber alle seine Kanten.
    for (int pass = 0; pass < 24; ++pass) {
        QSet<QPair<Key, Key>> open;
        QVector3D from(1e30f, 1e30f, 1e30f), to = -from; // Kasten um alle zu teilenden Kanten
        for (qsizetype i = 0; i < m->triangles(); ++i) {
            const QVector3D *t = m->v.constData() + i * 3;
            const float longest = qMax((t[1] - t[0]).lengthSquared(), qMax((t[2] - t[1]).lengthSquared(), (t[0] - t[2]).lengthSquared()));
            if (longest <= d2)
                continue;
            bool out = false;
            for (int k = 0; k < 3; ++k)
                out |= (t[0][k] < lo[k] && t[1][k] < lo[k] && t[2][k] < lo[k]) || (t[0][k] > hi[k] && t[1][k] > hi[k] && t[2][k] > hi[k]);
            if (out || QVector3D::dotProduct(normalOf(t), normal) < -.2f)
                continue;
            const float near2 = qMin(qMin(reach(a, t), reach(b, t)), qMin(gap(a, b, t[0], t[1]), qMin(gap(a, b, t[1], t[2]), gap(a, b, t[2], t[0]))));
            if (near2 >= r2)
                continue;
            for (int k = 0; k < 3; ++k) {
                const auto &p = t[k], &q = t[(k + 1) % 3];
                // Nur die langen Kanten teilen, sonst werden schmale Dreiecke endlos klein.
                if ((q - p).lengthSquared() > qMax(d2, longest * .3f)) {
                    open.insert({key(p), key(q)});
                    open.insert({key(q), key(p)});
                    for (int j = 0; j < 3; ++j) {
                        from[j] = qMin(from[j], qMin(p[j], q[j]));
                        to[j] = qMax(to[j], qMax(p[j], q[j]));
                    }
                }
            }
        }
        if (open.isEmpty())
            break;
        const qsizetype before = m->triangles();
        refine(m, [&](const QVector3D &p, const QVector3D &q) {
            for (int j = 0; j < 3; ++j)
                if (p[j] < from[j] || p[j] > to[j] || q[j] < from[j] || q[j] > to[j])
                    return false;
            return open.contains({key(p), key(q)});
        });
        if (m->triangles() == before)
            break;
    }
    bool changed = false;
    if (m->paint.size() != m->triangles())
        m->paint.fill(0, m->triangles());
    for (qsizetype i = 0; i < m->triangles(); ++i) {
        const QVector3D *t = m->v.constData() + i * 3;
        const auto c = (t[0] + t[1] + t[2]) / 3;
        if (c.x() < lo.x() || c.y() < lo.y() || c.z() < lo.z() || c.x() > hi.x() || c.y() > hi.y() || c.z() > hi.z())
            continue;
        if (m->paint.at(i) == value || gap(c, c, a, b) > r2 || QVector3D::dotProduct(normalOf(t), normal) < -.2f)
            continue;
        m->paint[i] = value;
        changed = true;
    }
    return changed;
}

bool Paint::flood(Mesh *m, const QVector3D &at, const QVector3D &normal, float angle, quint8 value)
{
    const qsizetype n = m->triangles();
    if (m->paint.size() != n)
        m->paint.fill(0, n);
    qsizetype start = -1;
    float best = 1e30f;
    for (qsizetype i = 0; i < n; ++i) {
        const QVector3D *t = m->v.constData() + i * 3;
        // An Kanten entscheidet die Seite, auf die man schaut.
        const float d = reach(at, t) + (QVector3D::dotProduct(normalOf(t), normal) > .7f ? 0.f : 1e-3f);
        if (d < best) {
            best = d;
            start = i;
        }
    }
    if (start < 0)
        return false;
    QMultiHash<QPair<Key, Key>, int> next;
    next.reserve(n * 3);
    QVector<QVector3D> normals(n);
    for (qsizetype i = 0; i < n; ++i) {
        const QVector3D *t = m->v.constData() + i * 3;
        normals[i] = normalOf(t);
        for (int k = 0; k < 3; ++k)
            next.insert({key(t[k]), key(t[(k + 1) % 3])}, int(i));
    }
    const float limit = angle >= 180 ? -2 : std::cos(qDegreesToRadians(angle));
    const quint8 from = m->paint.at(start);
    if (from == value)
        return false;
    const auto around = [&](int i, const auto &visit) {
        const QVector3D *t = m->v.constData() + qsizetype(i) * 3;
        for (int k = 0; k < 3; ++k) {
            const auto edge = qMakePair(key(t[(k + 1) % 3]), key(t[k])); // der Nachbar laeuft andersherum
            for (auto it = next.constFind(edge); it != next.cend() && it.key() == edge; ++it)
                visit(*it);
        }
    };
    const auto area = [&](int i) {
        const QVector3D *t = m->v.constData() + qsizetype(i) * 3;
        return double(QVector3D::crossProduct(t[1] - t[0], t[2] - t[0]).length()) / 2;
    };
    QVector<bool> seen(n, false);
    QVector<int> todo{int(start)};
    seen[start] = true;
    double filled = 0;
    for (qsizetype at = 0; at < todo.size(); ++at) {
        const int i = todo[at];
        filled += area(i);
        around(i, [&](int j) {
            const bool flat = normals[i].isNull() || normals[j].isNull() || QVector3D::dotProduct(normals[i], normals[j]) >= limit;
            if (seen[j] || m->paint.at(j) != from || !flat)
                return;
            seen[j] = true;
            todo << j;
        });
    }
    // Sprenkel in Falten: winzige Reste, die an die gefuellte Flaeche grenzen, gehen mit.
    const qsizetype outline = todo.size();
    for (qsizetype at = 0; at < outline; ++at)
        around(todo[at], [&](int j) {
            if (seen[j] || m->paint.at(j) != from)
                return;
            QVector<int> speck{j};
            seen[j] = true;
            double size = 0;
            for (qsizetype s = 0; s < speck.size(); ++s) {
                size += area(speck[s]);
                around(speck[s], [&](int o) {
                    if (!seen[o] && m->paint.at(o) == from) {
                        seen[o] = true;
                        speck << o;
                    }
                });
            }
            if (size < filled * .002)
                todo << speck;
        });
    for (int i : std::as_const(todo))
        m->paint[i] = value;
    return true;
}

QByteArray Paint::code(quint8 value)
{
    if (value < 3)
        return value ? QByteArray::number(value * 4) : QByteArray();
    if (value > 17)
        return {};
    return QByteArray::number(value - 3, 16).toUpper() + "C";
}

bool Paint::decode(const QByteArray &code, const QVector3D (&t)[3], quint8 rest, Mesh *out)
{
    const auto v0 = out->v.size(), p0 = out->paint.size();
    qsizetype at = code.size();
    const auto nibble = [&]() -> int {
        if (at <= 0)
            return -1;
        const char c = code[--at];
        return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    };
    const std::function<bool(QVector3D, QVector3D, QVector3D, int)> read = [&](QVector3D a, QVector3D b, QVector3D c, int depth) {
        const int n = nibble();
        if (n < 0 || depth > 16)
            return false;
        const int sides = n & 3;
        if (!sides) {
            int state = n >> 2;
            if (state == 3) {
                const int more = nibble();
                const int last = more == 15 ? nibble() : 0;
                if (more < 0 || last < 0)
                    return false;
                state = more == 15 ? last + 18 : more + 3;
            }
            out->v << a << b << c;
            out->paint << quint8(state ? state : rest);
            return true;
        }
        const int special = sides == 3 ? 0 : n >> 2;
        if (special > 2)
            return false;
        const QVector3D in[3] = {a, b, c};
        const auto x = in[special], y = in[(special + 1) % 3], z = in[(special + 2) % 3];
        // Reihenfolge der Kinder wie in TriangleSelector::perform_split, gespeichert von hinten.
        if (sides == 1) {
            const auto m = mid(y, z);
            return read(m, z, x, depth + 1) && read(x, y, m, depth + 1);
        }
        if (sides == 2) {
            const auto p = mid(x, y), q = mid(x, z);
            return read(y, z, q, depth + 1) && read(p, y, q, depth + 1) && read(x, p, q, depth + 1);
        }
        const auto p = mid(x, y), q = mid(y, z), r = mid(z, x);
        return read(p, q, r, depth + 1) && read(q, z, r, depth + 1) && read(p, y, q, depth + 1) && read(x, p, r, depth + 1);
    };
    if (read(t[0], t[1], t[2], 0) && at == 0)
        return true;
    out->v.resize(v0);
    out->paint.resize(p0);
    out->v << t[0] << t[1] << t[2];
    out->paint << rest;
    return false;
}

void Paint::weld(Mesh *m)
{
    QSet<Key> points;
    points.reserve(m->v.size() / 4);
    for (const auto &p : std::as_const(m->v))
        points.insert(key(p));
    refine(m, [&points](const QVector3D &a, const QVector3D &b) {
        const auto c = key(mid(a, b));
        return c != key(a) && c != key(b) && points.contains(c);
    });
}
