#include "Mesh.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QXmlStreamReader>
#include <QtEndian>
#include <QtMath>
#include <cstring>
#include <private/qzipreader_p.h>

namespace {
constexpr qsizetype MaxTriangles = 20'000'000;

bool finite(const QVector3D &p) { return qIsFinite(p.x()) && qIsFinite(p.y()) && qIsFinite(p.z()); }

bool loadStl(const QByteArray &d, Mesh *m)
{
    // Binaer erkennt man an der Laenge: auch binaere Dateien beginnen gern mit "solid".
    if (d.size() >= 84) {
        const quint32 n = qFromLittleEndian<quint32>(d.constData() + 80);
        if (n > 0 && n <= MaxTriangles && d.size() >= 84 + qsizetype(n) * 50) {
            m->v.reserve(qsizetype(n) * 3);
            const char *p = d.constData() + 84;
            for (quint32 i = 0; i < n; ++i, p += 50) {
                float f[9];
                for (int k = 0; k < 9; ++k)
                    f[k] = qFromLittleEndian<float>(p + 12 + k * 4);
                const QVector3D a(f[0], f[1], f[2]), b(f[3], f[4], f[5]), c(f[6], f[7], f[8]);
                if (finite(a) && finite(b) && finite(c))
                    m->v << a << b << c;
            }
            return !m->v.isEmpty();
        }
    }
    for (const auto &raw : d.split('\n')) {
        const auto l = raw.simplified();
        if (!l.startsWith("vertex "))
            continue;
        const auto t = l.split(' ');
        if (t.size() < 4)
            return false;
        m->v << QVector3D(t[1].toFloat(), t[2].toFloat(), t[3].toFloat());
    }
    return !m->v.isEmpty() && m->v.size() % 3 == 0;
}

bool loadObj(const QByteArray &d, Mesh *m)
{
    QVector<QVector3D> pts;
    for (const auto &raw : d.split('\n')) {
        const auto t = raw.simplified().split(' ');
        if (t[0] == "v" && t.size() >= 4) {
            pts << QVector3D(t[1].toFloat(), t[2].toFloat(), t[3].toFloat());
        } else if (t[0] == "f" && t.size() >= 4) {
            QVector<QVector3D> face;
            for (int i = 1; i < t.size(); ++i) {
                int k = t[i].split('/')[0].toInt();
                k = k < 0 ? int(pts.size()) + k : k - 1;
                if (k < 0 || k >= pts.size())
                    return false;
                face << pts[k];
            }
            for (int i = 2; i < face.size(); ++i)
                m->v << face[0] << face[i - 1] << face[i];
        }
    }
    return !m->v.isEmpty();
}

// --- 3MF ---------------------------------------------------------------------
struct Component { QString path; int id; QMatrix4x4 tf; };
struct Object { QString name; QVector<QVector3D> v; QVector<Component> parts; };
using ObjectMap = QHash<QString, Object>; // "pfad#id"

QMatrix4x4 matrix(QStringView s)
{
    const auto t = s.toString().simplified().split(' ');
    if (t.size() != 12)
        return {};
    float f[12];
    for (int i = 0; i < 12; ++i)
        f[i] = t[i].toFloat();
    return {f[0], f[3], f[6], f[9], f[1], f[4], f[7], f[10], f[2], f[5], f[8], f[11], 0, 0, 0, 1};
}

QString norm(const QString &p) { return p.startsWith('/') ? p.mid(1) : p; }

// Namensraum-Praefixe sind frei waehlbar, deshalb nur nach lokalem Namen suchen.
QString attr(const QXmlStreamReader &x, QLatin1String name)
{
    for (const auto &a : x.attributes())
        if (a.name() == name)
            return a.value().toString();
    return {};
}

bool parseModel(const QByteArray &xml, const QString &path, ObjectMap *objects, QVector<Component> *build, double *unit)
{
    QXmlStreamReader x(xml);
    QString key;
    QVector<QVector3D> pts;
    while (!x.atEnd()) {
        if (x.readNext() == QXmlStreamReader::EndElement && x.name() == QLatin1String("object"))
            key.clear();
        if (!x.isStartElement())
            continue;
        const auto n = x.name();
        const auto a = [&x](const char *k) { return x.attributes().value(QLatin1String(k)); };
        if (n == QLatin1String("model")) {
            const auto u = a("unit");
            *unit = u == QLatin1String("inch") ? 25.4 : u == QLatin1String("centimeter") ? 10
                : u == QLatin1String("meter") ? 1000 : u == QLatin1String("foot") ? 304.8
                : u == QLatin1String("micron") ? .001 : 1;
        } else if (n == QLatin1String("object")) {
            key = path + "#" + a("id").toString();
            (*objects)[key].name = a("name").toString();
            pts.clear();
        } else if (n == QLatin1String("vertex")) {
            pts << QVector3D(a("x").toFloat(), a("y").toFloat(), a("z").toFloat());
        } else if (n == QLatin1String("triangle") && !key.isEmpty()) {
            const int i[3] = {a("v1").toInt(), a("v2").toInt(), a("v3").toInt()};
            for (int k : i)
                if (k < 0 || k >= pts.size())
                    return false;
            (*objects)[key].v << pts[i[0]] << pts[i[1]] << pts[i[2]];
        } else if (n == QLatin1String("component") || n == QLatin1String("item")) {
            const QString p = attr(x, QLatin1String("path"));
            Component c{p.isEmpty() ? path : norm(p), a("objectid").toInt(), matrix(a("transform"))};
            if (n == QLatin1String("item"))
                build->append(c);
            else if (!key.isEmpty())
                (*objects)[key].parts.append(c);
        }
    }
    return !x.hasError();
}

void collect(const ObjectMap &objects, const Component &c, const QMatrix4x4 &tf, Mesh *out, int depth)
{
    const auto it = objects.find(c.path + "#" + QString::number(c.id));
    if (it == objects.end() || depth > 8 || out->v.size() > MaxTriangles * 3)
        return;
    const QMatrix4x4 m = tf * c.tf;
    if (out->name.isEmpty())
        out->name = it->name;
    for (const auto &p : it->v)
        out->v << m.map(p);
    for (const auto &part : it->parts)
        collect(objects, part, m, out, depth + 1);
}

QVector<Mesh> load3mf(const QString &path, QString *error)
{
    QZipReader zip(path);
    ObjectMap objects;
    QVector<Component> build;
    double unit = 1;
    qint64 total = 0;
    for (const auto &f : zip.fileInfoList()) {
        if (!f.filePath.endsWith(".model", Qt::CaseInsensitive))
            continue;
        total += f.size;
        if (f.size < 0 || total > 2'000'000'000) { // schuetzt vor Zip-Bomben
            *error = QStringLiteral("Die 3MF-Datei ist zu groß.");
            return {};
        }
        const bool root = f.filePath.compare("3D/3dmodel.model", Qt::CaseInsensitive) == 0;
        QVector<Component> items;
        double u = 1;
        if (!parseModel(zip.fileData(f.filePath), norm(f.filePath), &objects, &items, &u)) {
            *error = QStringLiteral("Die 3MF-Datei ist beschädigt.");
            return {};
        }
        if (root) {
            build = items;
            unit = u;
        }
    }
    QVector<Mesh> out;
    QMatrix4x4 scale;
    scale.scale(float(unit));
    for (const auto &c : build) {
        Mesh m;
        collect(objects, c, scale, &m, 0);
        if (!m.v.isEmpty())
            out << m;
    }
    return out;
}
}

QVector<Mesh> Mesh::load(const QString &path, QString *error)
{
    error->clear();
    const QFileInfo info(path);
    const auto ext = info.suffix().toLower();
    QVector<Mesh> out;
    if (ext == "3mf") {
        out = load3mf(path, error);
    } else if (ext == "stl" || ext == "obj") {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            *error = QStringLiteral("„%1“ lässt sich nicht öffnen.").arg(info.fileName());
            return {};
        }
        Mesh m;
        const auto d = f.readAll();
        if (ext == "stl" ? loadStl(d, &m) : loadObj(d, &m))
            out << m;
    } else {
        *error = QStringLiteral("Lamina öffnet STL, 3MF und OBJ. „%1“ gehört nicht dazu.").arg(info.fileName());
        return {};
    }
    if (out.isEmpty() && error->isEmpty())
        *error = QStringLiteral("In „%1“ steckt kein lesbares Modell.").arg(info.fileName());
    for (auto &m : out)
        if (m.name.isEmpty() || out.size() == 1)
            m.name = info.completeBaseName();
    return out;
}

void Mesh::bounds(QVector3D *lo, QVector3D *hi, const QMatrix4x4 &m) const
{
    if (v.isEmpty()) {
        *lo = *hi = {};
        return;
    }
    *lo = *hi = m.map(v[0]);
    for (const auto &p : v) {
        const auto q = m.map(p);
        *lo = {qMin(lo->x(), q.x()), qMin(lo->y(), q.y()), qMin(lo->z(), q.z())};
        *hi = {qMax(hi->x(), q.x()), qMax(hi->y(), q.y()), qMax(hi->z(), q.z())};
    }
}

double Mesh::volume() const
{
    double s = 0;
    for (qsizetype i = 0; i + 2 < v.size(); i += 3)
        s += double(QVector3D::dotProduct(v[i], QVector3D::crossProduct(v[i + 1], v[i + 2])));
    return qAbs(s) / 6;
}

QVector3D Mesh::bestDown() const
{
    // Flaechen gleicher Ebene (Normale + Abstand) zaehlen zusammen. Nur Ebenen
    // am Rand des Modells taugen als Auflage, sonst laege etwas darunter.
    struct Plane { QVector3D n; double d, area; };
    QHash<QString, Plane> planes;
    for (qsizetype i = 0; i + 2 < v.size(); i += 3) {
        const auto c = QVector3D::crossProduct(v[i + 1] - v[i], v[i + 2] - v[i]);
        const double a = double(c.length()) / 2;
        if (a < 1e-6)
            continue;
        const auto n = c.normalized();
        const double d = double(QVector3D::dotProduct(n, v[i]));
        auto &p = planes[QStringLiteral("%1 %2 %3 %4").arg(qRound(n.x() * 50)).arg(qRound(n.y() * 50))
                             .arg(qRound(n.z() * 50)).arg(qRound(d * 5))];
        p = {n, d, p.area + a};
    }
    QVector<Plane> sorted(planes.cbegin(), planes.cend());
    std::sort(sorted.begin(), sorted.end(), [](const Plane &a, const Plane &b) { return a.area > b.area; });
    for (int i = 0; i < qMin<qsizetype>(24, sorted.size()); ++i) {
        const auto &p = sorted[i];
        if (std::all_of(v.cbegin(), v.cend(), [&p](const QVector3D &q) {
                return double(QVector3D::dotProduct(p.n, q)) <= p.d + .15; }))
            return p.n;
    }
    return {0, 0, -1};
}

bool Mesh::writeStl(const QString &path, const QMatrix4x4 &m, QString *error) const
{
    QByteArray d(84 + triangles() * 50, '\0');
    qToLittleEndian<quint32>(quint32(triangles()), d.data() + 80);
    char *p = d.data() + 84;
    const bool flip = m.determinant() < 0;
    for (qsizetype i = 0; i + 2 < v.size(); i += 3, p += 50) {
        QVector3D t[3] = {m.map(v[i]), m.map(v[i + 1]), m.map(v[i + 2])};
        if (flip)
            std::swap(t[1], t[2]);
        const auto n = QVector3D::crossProduct(t[1] - t[0], t[2] - t[0]).normalized();
        const float f[12] = {n.x(), n.y(), n.z(), t[0].x(), t[0].y(), t[0].z(),
                             t[1].x(), t[1].y(), t[1].z(), t[2].x(), t[2].y(), t[2].z()};
        for (int k = 0; k < 12; ++k)
            qToLittleEndian<float>(f[k], p + k * 4);
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(d) != d.size()) {
        *error = QStringLiteral("Zwischendatei lässt sich nicht schreiben: %1").arg(f.errorString());
        return false;
    }
    return true;
}

Mesh Mesh::box(const QString &name, float x, float y, float z)
{
    const auto p = [=](int i) { return QVector3D(i & 1 ? x : 0, i & 2 ? y : 0, i & 4 ? z : 0); };
    Mesh m{name, {}};
    for (int i : {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5})
        m.v << p(i);
    return m;
}
