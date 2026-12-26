#include "GCode.h"

#include <QHash>
#include <QSize>
#include <QtMath>
#include <charconv>
#include <string_view>

namespace {
double number(std::string_view s)
{
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    double v = 0;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

GCodeDoc::Role roleOf(std::string_view n)
{
    static const QHash<QByteArray, GCodeDoc::Role> map{
        {"Outer wall", GCodeDoc::OuterWall}, {"Overhang wall", GCodeDoc::OuterWall},
        {"Inner wall", GCodeDoc::InnerWall}, {"Sparse infill", GCodeDoc::Sparse},
        {"Internal solid infill", GCodeDoc::Solid}, {"Gap infill", GCodeDoc::Solid},
        {"Top surface", GCodeDoc::Top}, {"Ironing", GCodeDoc::Ironed},
        {"Bottom surface", GCodeDoc::Bottom}, {"Bridge", GCodeDoc::Bridge},
        {"Internal Bridge", GCodeDoc::Bridge}, {"Support", GCodeDoc::Support},
        {"Support interface", GCodeDoc::Support}, {"Support transition", GCodeDoc::Support},
        {"Brim", GCodeDoc::Support}, {"Skirt", GCodeDoc::Support}, {"Prime tower", GCodeDoc::Tower}};
    return map.value(QByteArray(n.data(), qsizetype(n.size())), GCodeDoc::Other);
}

template<typename F> void eachLine(const QByteArray &d, F f)
{
    const char *p = d.constData(), *end = p + d.size();
    while (p < end) {
        const char *q = static_cast<const char *>(memchr(p, '\n', size_t(end - p)));
        if (!q)
            q = end;
        std::string_view l(p, size_t(q - p));
        if (!l.empty() && l.back() == '\r')
            l.remove_suffix(1);
        f(l);
        p = q + 1;
    }
}

bool starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }
}

GCodeDoc GCodeDoc::parse(const QByteArray &data)
{
    GCodeDoc doc;
    double x = 0, y = 0, z = 0, e = 0, feed = 50;
    bool absE = true, absXYZ = true, custom = true;
    float width = .42f, height = .2f;
    Role role = Other;
    int slot = 0;
    eachLine(data, [&](std::string_view l) {
        if (l.empty())
            return;
        if (l[0] == ';') {
            if (l == ";LAYER_CHANGE") {
                doc.layerStart << int(doc.segments.size());
                doc.layerZ << float(z);
            } else if (starts(l, ";Z:") && !doc.layerZ.isEmpty()) {
                doc.layerZ.last() = float(number(l.substr(3)));
            } else if (starts(l, ";TYPE:")) {
                custom = l.substr(6) == "Custom";
                role = roleOf(l.substr(6));
            } else if (starts(l, ";WIDTH:")) {
                width = float(number(l.substr(7)));
            } else if (starts(l, ";HEIGHT:")) {
                height = float(number(l.substr(8)));
            }
            return;
        }
        if (const auto c = l.find(';'); c != l.npos)
            l = l.substr(0, c);
        if (l[0] == 'T' && l.size() > 1 && l[1] >= '0' && l[1] <= '9') {
            slot = int(number(l.substr(1)));
            return;
        }
        if (starts(l, "M82")) absE = true;
        else if (starts(l, "M83")) absE = false;
        else if (starts(l, "G90")) absXYZ = true;
        else if (starts(l, "G91")) absXYZ = false;
        const bool set = starts(l, "G92");
        if (!set && !starts(l, "G1 ") && !starts(l, "G0 "))
            return;
        double nx = x, ny = y, nz = z, de = 0;
        for (size_t i = 2; i < l.size(); ++i) {
            if (l[i - 1] != ' ')
                continue;
            const double v = number(l.substr(i + 1, l.find(' ', i) - i - 1));
            const bool rel = !absXYZ && !set;
            switch (l[i]) {
            case 'X': nx = rel ? x + v : v; break;
            case 'Y': ny = rel ? y + v : v; break;
            case 'Z': nz = rel ? z + v : v; break;
            case 'E':
                if (set) { e = v; }
                else if (absE) { de = v - e; e = v; }
                else { de = v; }
                break;
            case 'F': feed = v / 60; break;
            }
        }
        if (!set && de > 0 && !custom && !doc.layerZ.isEmpty() && (nx != x || ny != y)) {
            doc.segments.append({QVector3D(float(x), float(y), float(z)), QVector3D(float(nx), float(ny), float(nz)),
                                 width, height, float(feed), quint16(qMin(65535, doc.layers() - 1)), role,
                                 quint8(qBound(0, slot, 15))});
            doc.maxFeed = qMax(doc.maxFeed, float(feed));
        }
        x = nx; y = ny; z = nz;
    });
    return doc;
}

SliceStats SliceStats::parse(const QByteArray &data)
{
    SliceStats s;
    eachLine(data, [&s](std::string_view l) {
        if (l.empty() || l[0] != ';')
            return;
        const auto eq = l.find("= ");
        if (eq == l.npos)
            return;
        const auto v = l.substr(eq + 2);
        const auto sum = [v] {
            double t = 0;
            for (const auto &part : QByteArray(v.data(), qsizetype(v.size())).split(','))
                t += part.trimmed().toDouble();
            return t;
        };
        if (starts(l, "; estimated printing time (normal mode)")) {
            s.seconds = 0;
            for (const auto &part : QByteArray(v.data(), qsizetype(v.size())).split(' ')) {
                if (part.isEmpty())
                    continue;
                const double n = part.chopped(1).toDouble();
                const char u = part.back();
                s.seconds += n * (u == 'd' ? 86400 : u == 'h' ? 3600 : u == 'm' ? 60 : 1);
            }
        } else if (starts(l, "; total filament used [g]")) {
            s.grams = number(v);
        } else if (starts(l, "; filament used [g]")) {
            s.gramsPer.clear();
            for (const auto &part : QByteArray(v.data(), qsizetype(v.size())).split(','))
                s.gramsPer << part.trimmed().toDouble();
        } else if (starts(l, "; filament used [mm]")) {
            s.meters = sum() / 1000;
        } else if (starts(l, "; total filament change")) {
            s.changes = int(number(v));
        }
    });
    return s;
}

namespace {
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

void PostProcess::addTime(QByteArray *gcode, double seconds)
{
    auto &out = *gcode;
    if (seconds <= 0)
        return;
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
        out.replace(from, to - from, duration(t + seconds));
    }
}

QByteArray PostProcess::run(const QByteArray &in, const QString &printerId, const Tower &tower,
                            const QVector<QByteArray> &pngs, const QVector<QSize> &sizes)
{
    const bool mini = printerId == "prusa-mini";
    QByteArray out;
    out.reserve(in.size() + 4096);
    double lastValue = -1e9;
    const auto pa = [mini](double v) {
        const auto n = QByteArray::number(v, 'g', 4);
        return mini ? "M572 S" + n : "SET_PRESSURE_ADVANCE ADVANCE=" + n;
    };
    eachLine(in, [&](std::string_view l) {
        const bool klipperPa = starts(l, "SET_PRESSURE_ADVANCE ADVANCE=");
        const bool marlinPa = starts(l, "M900 K");
        if (klipperPa || marlinPa) {
            if (tower.kind == "pa")
                return; // der Turm setzt den Wert selbst
            const auto eq = klipperPa ? sizeof("SET_PRESSURE_ADVANCE ADVANCE=") - 1 : 6;
            const auto v = l.substr(eq, l.find_first_of("; ", eq) - eq);
            // Kobra: ein direkt angehaengter Kommentar macht den Wert bei Anycubics
            // Klipper zu 0 (OrcaSlicer PR 18413). MINI+: Prusa nutzt M572 statt M900.
            out += pa(number(v)) + " ; Lamina\n";
            return;
        }
        out.append(l.data(), qsizetype(l.size()));
        out += '\n';
        if (l == "; HEADER_BLOCK_END" && !pngs.isEmpty()) {
            out += "\n; THUMBNAIL_BLOCK_START\n";
            for (int i = 0; i < pngs.size(); ++i) {
                const auto b = pngs[i].toBase64();
                out += "\n;\n; thumbnail begin " + QByteArray::number(sizes[i].width()) + "x"
                    + QByteArray::number(sizes[i].height()) + " " + QByteArray::number(b.size()) + "\n";
                for (qsizetype k = 0; k < b.size(); k += 78)
                    out += "; " + b.mid(k, 78) + "\n";
                out += "; thumbnail end\n";
            }
            out += "; THUMBNAIL_BLOCK_END\n";
        } else if ((tower.kind == "pa" || tower.kind == "temp") && starts(l, ";Z:")) {
            const double v = tower.start + tower.step * qFloor((number(l.substr(3)) - 1e-3) / tower.band);
            if (qAbs(v - lastValue) > 1e-9) {
                out += (tower.kind == "pa" ? pa(v) : "M104 S" + QByteArray::number(qRound(v))) + " ; Lamina Testturm\n";
                lastValue = v;
            }
        }
    });
    return out;
}

QByteArray PostProcess::withPauses(const QByteArray &in, const QString &printerId, const QVector<Pause> &pauses)
{
    if (pauses.isEmpty())
        return in;
    QByteArray out;
    out.reserve(in.size() + 64 * pauses.size());
    QVector<bool> done(pauses.size(), false);
    eachLine(in, [&](std::string_view l) {
        out.append(l.data(), qsizetype(l.size()));
        out += '\n';
        if (!starts(l, ";Z:"))
            return;
        const double z = number(l.substr(3));
        for (int i = 0; i < pauses.size(); ++i)
            if (!done[i] && z >= pauses[i].z - 1e-3) {
                done[i] = true;
                // Beide Hersteller nutzen M601 in ihrem Pausenfeld, Prusa kennt dazu M600.
                out += pauses[i].color && printerId == "prusa-mini" ? "M600 ; Lamina Farbwechsel\n" : "M601 ; Lamina Pause\n";
            }
    });
    return out;
}
