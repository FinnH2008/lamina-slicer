#include "Mesh.h"
#include "Paint.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QXmlStreamReader>
#include <QtEndian>
#include <QtMath>
#include <cstring>
#include <limits>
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
struct Object {
    QString name;
    QVector<QVector3D> v;
    QVector<Component> parts;
    QHash<int, QByteArray> code;  // bemalte Dreiecke, Schreibweise der Slicer
    QHash<int, QRgb> rgb;         // Farben nach dem 3MF-Standard
};
using ObjectMap = QHash<QString, Object>; // "pfad#id"

// Welche Spule zu welchem Teil gehoert, aus den Zusatzdateien der Slicer.
struct Volume { int first = 0, last = std::numeric_limits<int>::max(), extruder = 0; bool solid = true; };
struct Setup {
    QHash<int, int> object;                  // Objekt -> Spule
    QHash<QPair<int, int>, Volume> part;     // Objekt, Teil (Orca, Bambu)
    QHash<int, QVector<Volume>> ranges;      // Objekt -> Dreiecksbereiche (Prusa)
    QVector<QColor> spools;
    QHash<QRgb, int> standard;               // Farbe -> Nummer
    bool leftOut = false;
};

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
    QHash<int, QVector<QRgb>> colours; // basematerials und colorgroup
    int group = -1, pid = -1, pindex = 0;
    const auto rgb = [](const QString &text) { // #RRGGBB oder #RRGGBBAA
        const QColor c(text.left(7));
        return c.isValid() ? c.rgb() : 0;
    };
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
            pid = a("pid").isEmpty() ? -1 : a("pid").toInt();
            pindex = a("pindex").toInt();
        } else if (n == QLatin1String("basematerials") || n == QLatin1String("colorgroup")) {
            group = a("id").toInt();
        } else if (n == QLatin1String("base")) {
            colours[group] << rgb(a("displaycolor").toString());
        } else if (n == QLatin1String("color")) {
            colours[group] << rgb(a("color").toString());
        } else if (n == QLatin1String("vertex")) {
            pts << QVector3D(a("x").toFloat(), a("y").toFloat(), a("z").toFloat());
        } else if (n == QLatin1String("triangle") && !key.isEmpty()) {
            const int i[3] = {a("v1").toInt(), a("v2").toInt(), a("v3").toInt()};
            for (int k : i)
                if (k < 0 || k >= pts.size())
                    return false;
            auto &o = (*objects)[key];
            const int at = int(o.v.size() / 3);
            o.v << pts[i[0]] << pts[i[1]] << pts[i[2]];
            auto code = a("paint_color");
            if (code.isEmpty())
                code = a("slic3rpe:mmu_segmentation");
            if (!code.isEmpty())
                o.code[at] = code.toLatin1();
            const auto &list = colours.value(a("pid").isEmpty() ? pid : a("pid").toInt());
            const int c = a("p1").isEmpty() ? pindex : a("p1").toInt();
            if (c >= 0 && c < list.size() && list[c])
                o.rgb[at] = list[c];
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

// Orca und Bambu: Metadata/model_settings.config, Prusa: Metadata/Slic3r_PE_model.config
void parseSetup(const QByteArray &xml, Setup *s)
{
    QXmlStreamReader x(xml);
    int object = -1, part = -1;
    Volume v;
    bool inside = false, ranged = false;
    while (!x.atEnd()) {
        x.readNext();
        const auto n = x.name();
        const bool volume = n == QLatin1String("part") || n == QLatin1String("volume");
        if (x.isEndElement() && volume && inside) {
            if (ranged)
                s->ranges[object] << v;
            else
                s->part[{object, part}] = v;
            inside = false;
        }
        if (!x.isStartElement())
            continue;
        const auto a = [&x](const char *k) { return x.attributes().value(QLatin1String(k)); };
        if (n == QLatin1String("object")) {
            object = a("id").toInt();
        } else if (volume) {
            v = {};
            inside = true;
            ranged = !a("firstid").isEmpty();
            part = a("id").toInt();
            if (ranged) {
                v.first = a("firstid").toInt();
                v.last = a("lastid").toInt();
            }
            v.solid = a("subtype").isEmpty() || a("subtype") == QLatin1String("normal_part");
        } else if (n == QLatin1String("metadata")) {
            if (a("key") == QLatin1String("extruder"))
                (inside ? v.extruder : s->object[object]) = a("value").toInt();
            if (inside && a("key") == QLatin1String("volume_type"))
                v.solid = a("value") == QLatin1String("ModelPart");
        }
    }
}

void collect(const ObjectMap &objects, const Component &c, const QMatrix4x4 &tf, Setup *setup, int root, Mesh *out, int depth)
{
    const auto it = objects.find(c.path + "#" + QString::number(c.id));
    if (it == objects.end() || depth > 8 || out->v.size() > MaxTriangles * 3)
        return;
    const QMatrix4x4 m = tf * c.tf;
    if (out->name.isEmpty())
        out->name = it->name;
    const auto part = setup->part.value({root, c.id});
    if (!part.solid) {
        setup->leftOut = true;
        return;
    }
    const auto ranges = setup->ranges.value(root);
    Mesh own;
    own.v.reserve(it->v.size());
    for (int i = 0; i < it->v.size() / 3; ++i) {
        const QVector3D t[3] = {it->v[i * 3], it->v[i * 3 + 1], it->v[i * 3 + 2]};
        Volume v = part;
        for (const auto &r : ranges)
            if (i >= r.first && i <= r.last)
                v = r;
        if (!v.solid) {
            setup->leftOut = true;
            continue;
        }
        const quint8 rest = quint8(qBound(0, v.extruder ? v.extruder : setup->object.value(root), 64));
        const auto code = it->code.constFind(i);
        if (code != it->code.cend()) {
            Paint::decode(*code, t, qMax<quint8>(1, rest), &own);
            continue;
        }
        own.v << t[0] << t[1] << t[2];
        quint8 value = qMax<quint8>(1, rest);
        if (const auto rgb = it->rgb.value(i); rgb && setup->spools.isEmpty()) {
            if (!setup->standard.contains(rgb) && setup->standard.size() < 64)
                setup->standard.insert(rgb, int(setup->standard.size()) + 1);
            value = quint8(setup->standard.value(rgb, 1));
        }
        own.paint << value;
    }
    if (own.triangles() > it->v.size() / 3)
        Paint::weld(&own);
    for (const auto &p : std::as_const(own.v))
        out->v << m.map(p);
    out->paint << own.paint;
    for (const auto &p : it->parts)
        collect(objects, p, m, setup, root, out, depth + 1);
}

// PrusaSlicer und andere packen im Zip64-Format, QZipReader kennt nur das alte. Solange alles
// unter 4 GB bleibt, reicht es, die 64-Bit-Werte in die alten Felder zu schreiben.
QByteArray plainZip(QByteArray d)
{
    const auto u16 = [&](qsizetype at) { return qFromLittleEndian<quint16>(d.constData() + at); };
    const auto u32 = [&](qsizetype at) { return qFromLittleEndian<quint32>(d.constData() + at); };
    const auto u64 = [&](qsizetype at) { return qFromLittleEndian<quint64>(d.constData() + at); };
    const auto put = [&](qsizetype at, quint32 v) { qToLittleEndian(v, d.data() + at); };
    const auto end = d.lastIndexOf(QByteArray("PK\5\6", 4)), wide = d.lastIndexOf(QByteArray("PK\6\6", 4));
    if (end < 0 || end + 22 > d.size() || wide < 0 || wide + 56 > end)
        return d;
    const quint64 count = u64(wide + 32), start = u64(wide + 48);
    if (count > 65534 || start >= quint64(wide))
        return d;
    qToLittleEndian(quint16(count), d.data() + end + 8);
    qToLittleEndian(quint16(count), d.data() + end + 10);
    put(end + 12, quint32(u64(wide + 40)));
    put(end + 16, quint32(start));
    qsizetype at = qsizetype(start);
    for (quint64 i = 0; i < count && at + 46 <= wide && u32(at) == 0x02014b50; ++i) {
        const qsizetype extra = at + 46 + u16(at + 28), stop = extra + u16(at + 30);
        if (stop > wide)
            break;
        for (qsizetype e = extra; e + 4 <= stop; e += 4 + u16(e + 2)) {
            if (u16(e) != 1)
                continue;
            qsizetype v = e + 4;
            for (int field : {24, 20, 42}) // Groesse, gepackt, Anfang: nur, wo das alte Feld voll ist
                if (u32(at + field) == 0xffffffff && v + 8 <= stop) {
                    if (u64(v) < 0xffffffff)
                        put(at + field, quint32(u64(v)));
                    v += 8;
                }
        }
        if (u16(at + 6) == 45) // verlangt nur Zip64, das ist jetzt erledigt
            d[at + 6] = 20;
        at = stop + u16(at + 32);
    }
    return d;
}

QVector<Mesh> load3mf(const QString &path, QString *error, Mesh::Extras *extras)
{
    Setup setup;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("„%1“ lässt sich nicht öffnen.").arg(QFileInfo(path).fileName());
        return {};
    }
    QByteArray packed = plainZip(file.readAll());
    QBuffer buffer(&packed);
    buffer.open(QIODevice::ReadOnly);
    QZipReader zip(&buffer);
    ObjectMap objects;
    QVector<Component> build;
    double unit = 1;
    qint64 total = 0;
    for (const auto &f : zip.fileInfoList()) {
        const bool model = f.filePath.endsWith(".model", Qt::CaseInsensitive);
        const bool config = f.filePath.startsWith("Metadata/") && f.filePath.endsWith(".config");
        if (!model && !config)
            continue;
        total += f.size;
        if (f.size < 0 || total > 2'000'000'000) { // schuetzt vor Zip-Bomben
            *error = QStringLiteral("Die 3MF-Datei ist zu groß.");
            return {};
        }
        if (config) {
            const auto name = f.filePath.section('/', -1);
            if (name == "model_settings.config" || name == "Slic3r_PE_model.config")
                parseSetup(zip.fileData(f.filePath), &setup);
            QStringList spools;
            if (name == "project_settings.config")
                for (const auto &c : QJsonDocument::fromJson(zip.fileData(f.filePath)).object()["filament_colour"].toArray())
                    spools << c.toString();
            if (name == "Slic3r_PE.config")
                for (const auto &line : zip.fileData(f.filePath).split('\n'))
                    // extruder_colour gewinnt nur, wenn die Filamente keine eigene Farbe haben.
                    if (line.startsWith("; filament_colour =") || (spools.isEmpty() && line.startsWith("; extruder_colour =")))
                        spools = QString::fromUtf8(line.mid(line.indexOf('=') + 1)).trimmed().remove('"').split(';');
            for (const auto &c : std::as_const(spools))
                setup.spools << QColor(c.left(7));
            continue;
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
        collect(objects, c, scale, &setup, c.id, &m, 0);
        if (!m.v.isEmpty())
            out << m;
    }
    extras->palette = setup.spools;
    for (auto it = setup.standard.cbegin(); it != setup.standard.cend(); ++it) {
        extras->palette.resize(qMax<qsizetype>(extras->palette.size(), *it));
        extras->palette[*it - 1] = QColor(it.key());
    }
    extras->leftOut = setup.leftOut;
    QSet<quint8> used;
    for (const auto &m : std::as_const(out))
        for (const auto c : m.paint)
            used << c;
    if (used.size() < 2) // einfarbig: dann entscheidet die eingelegte Spule
        for (auto &m : out)
            m.paint.clear();
    return out;
}
}

QVector<Mesh> Mesh::load(const QString &path, QString *error, Extras *extras)
{
    Extras unused;
    error->clear();
    const QFileInfo info(path);
    const auto ext = info.suffix().toLower();
    QVector<Mesh> out;
    if (ext == "3mf") {
        out = load3mf(path, error, extras ? extras : &unused);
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
    Mesh m;
    m.name = name;
    for (int i : {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5})
        m.v << p(i);
    return m;
}
