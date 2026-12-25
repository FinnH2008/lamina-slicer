#include "Plate3mf.h"
#include "Paint.h"

#include <QBuffer>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <cstring>
#include <private/qzipwriter_p.h>

namespace {
QByteArray num(double v) { return QByteArray::number(v, 'g', 9); }
QByteArray meta(const QString &key, const QString &value)
{
    return "<metadata key=\"" + key.toHtmlEscaped().toUtf8() + "\" value=\"" + value.toHtmlEscaped().toUtf8() + "\"/>";
}
const QByteArray Head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
}

void Plate3mf::add(const QVector<QPair<Mesh, int>> &parts, const QVector3D &at, int slot,
                   const QMap<QString, QString> &params, const QJsonArray &ranges, const QVector<double> &heights)
{
    QByteArray components, volumes;
    for (const auto &[mesh, spool] : parts) {
        if (mesh.v.isEmpty())
            continue;
        const QByteArray id = QByteArray::number(++m_id);
        QByteArray points, triangles;
        QHash<QByteArray, int> index; // gleiche Ecken nur einmal, sonst waere das Netz offen
        index.reserve(mesh.v.size() / 4);
        const auto corner = [&](const QVector3D &p) {
            const float f[3] = {p.x() + 0.f, p.y() + 0.f, p.z() + 0.f};
            const QByteArray k(reinterpret_cast<const char *>(f), sizeof f);
            const auto it = index.constFind(k);
            if (it != index.cend())
                return *it;
            points += "<vertex x=\"" + num(double(f[0])) + "\" y=\"" + num(double(f[1])) + "\" z=\"" + num(double(f[2])) + "\"/>";
            const int n = int(index.size());
            index.insert(k, n);
            return n;
        };
        const bool painted = mesh.paint.size() == mesh.triangles();
        for (qsizetype i = 0; i < mesh.triangles(); ++i) {
            const int a = corner(mesh.v[i * 3]), b = corner(mesh.v[i * 3 + 1]), c = corner(mesh.v[i * 3 + 2]);
            if (a == b || b == c || a == c)
                continue;
            triangles += "<triangle v1=\"" + QByteArray::number(a) + "\" v2=\"" + QByteArray::number(b) + "\" v3=\"" + QByteArray::number(c) + '"';
            if (painted && mesh.paint[i])
                triangles += " paint_color=\"" + Paint::code(mesh.paint[i]) + '"';
            triangles += "/>";
        }
        m_meshes += "<object id=\"" + id + "\" type=\"model\"><mesh><vertices>" + points + "</vertices><triangles>" + triangles + "</triangles></mesh></object>\n";
        components += "<component objectid=\"" + id + "\"/>";
        volumes += "<part id=\"" + id + "\" subtype=\"normal_part\">" + meta("name", "Teil") + meta("extruder", QString::number(spool + 1)) + "</part>";
    }
    if (components.isEmpty())
        return;
    const QByteArray id = QByteArray::number(++m_id);
    ++m_count;
    m_objects += "<object id=\"" + id + "\" type=\"model\"><components>" + components + "</components></object>\n";
    m_build += "<item objectid=\"" + id + "\" transform=\"1 0 0 0 1 0 0 0 1 " + num(double(at.x())) + ' ' + num(double(at.y())) + " 0\" printable=\"1\"/>";
    m_config += "<object id=\"" + id + "\">" + meta("name", "Teil") + meta("extruder", QString::number(slot + 1));
    for (auto it = params.begin(); it != params.end(); ++it)
        m_config += meta(it.key(), it.value());
    m_config += volumes + "</object>\n";
    m_instances += "<model_instance>" + meta("object_id", id) + meta("instance_id", "0") + meta("identify_id", id) + "</model_instance>";
    if (!heights.isEmpty()) {
        QByteArrayList l;
        for (const double h : heights)
            l << num(h);
        m_heights += (m_heights.isEmpty() ? "object_id=" : "\nobject_id=") + QByteArray::number(m_count) + "|" + l.join(';');
    }
    if (ranges.isEmpty())
        return;
    m_ranges += "<object id=\"" + QByteArray::number(m_count) + "\">";
    for (const auto &r : ranges) {
        const auto o = r.toObject(), p = o["range_params"].toObject();
        m_ranges += "<range min_z=\"" + num(o["min_z"].toDouble()) + "\" max_z=\"" + num(o["max_z"].toDouble()) + "\">";
        for (auto it = p.begin(); it != p.end(); ++it)
            m_ranges += "<option opt_key=\"" + it.key().toUtf8() + "\">" + it.value().toString().toHtmlEscaped().toUtf8() + "</option>";
        m_ranges += "</range>";
    }
    m_ranges += "</object>";
}

bool Plate3mf::save(const QString &path, const QJsonObject &machine, QString *error) const
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = file.errorString();
        return false;
    }
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    QZipWriter zip(&buffer);
    zip.setCompressionPolicy(QZipWriter::NeverCompress); // lebt nur bis die Engine sie gelesen hat
    zip.addFile("[Content_Types].xml", Head + "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"model\" ContentType=\"application/vnd.ms-package.3dmanufacturing-3dmodel+xml\"/></Types>");
    zip.addFile("_rels/.rels", Head + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Target=\"/3D/3dmodel.model\" Id=\"rel-1\" Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel\"/></Relationships>");
    // Nur bei bekanntem Programmnamen liest die Engine Spulen und Lage mit.
    zip.addFile("3D/3dmodel.model", Head + "<model unit=\"millimeter\" xml:lang=\"en-US\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\">"
        "<metadata name=\"Application\">OrcaSlicer-2.5.4</metadata><metadata name=\"BambuStudio:3mfVersion\">1</metadata><resources>\n"
        + m_meshes + m_objects + "</resources><build>" + m_build + "</build></model>");
    zip.addFile("Metadata/model_settings.config", Head + "<config>\n" + m_config + "<plate>" + meta("plater_id", "1") + meta("plater_name", "Lamina")
        + meta("bed_type", "High Temp Plate") + m_instances + "</plate></config>");
    // Ohne Bettmasse nimmt die Engine 200 x 200 mm an und schiebt alles zur Mitte.
    QJsonObject bed{{"name", "project_settings"}, {"from", "project"}, {"version", "2.5.4.0"}};
    for (const char *k : {"printable_area", "printable_height"})
        if (machine.contains(QLatin1String(k)))
            bed[QLatin1String(k)] = machine[QLatin1String(k)];
    zip.addFile("Metadata/project_settings.config", QJsonDocument(bed).toJson());
    if (!m_ranges.isEmpty())
        zip.addFile("Metadata/layer_config_ranges.xml", Head + "<objects>" + m_ranges + "</objects>");
    if (!m_heights.isEmpty())
        zip.addFile("Metadata/layer_heights_profile.txt", m_heights);
    zip.close();
    if (zip.status() != QZipWriter::NoError || file.write(buffer.data()) != buffer.size()) {
        *error = file.errorString();
        return false;
    }
    return true;
}
