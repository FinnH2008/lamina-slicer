#include "App.h"
#include "core/Settings.h"
#include "core/Shape.h"
#include "core/Thumbnail.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent>
#include <QtMath>

namespace {
const QStringList Palette{"#2EC4D6", "#2456E6", "#F4F4F0", "#22252B"};

QString material(const Library::Printer &p, const QString &wanted)
{
    if (!p.material(wanted).isEmpty())
        return wanted;
    return p.id == "prusa-mini" ? "prusament-pla" : "anycubic-pla";
}
}

App::App(QObject *parent) : QObject(parent), m_engine(this), m_uploader(this),
    m_updater(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/update"), m_guide(this)
{
    QString error;
    if (!m_library.load(":/profiles", &error))
        qFatal("Profilbibliothek: %s", qPrintable(error));
    m_expert = m_settings.value("expert", false).toBool();
    m_welcomed = m_settings.value("welcomed", false).toBool();
    // Wer Lamina zum ersten Mal startet, braucht keine Neuigkeiten.
    m_newsWaiting = m_welcomed && m_settings.value("newsSeen").toString() != version();
    if (!m_welcomed)
        newsSeen();
    m_autoUpdate = m_settings.value("autoUpdate", true).toBool();
    connect(&m_updater, &Updater::ready, this, [this](const QString &v) {
        emit updateChanged();
        emit toast(QStringLiteral("Lamina %1 ist geladen und wird beim Beenden installiert.").arg(v), true);
    });
    // Kurz nach dem Start, danach alle sechs Stunden.
    connect(&m_updateTimer, &QTimer::timeout, this, [this] {
        m_updateTimer.setInterval(6 * 60 * 60 * 1000);
        if (canUpdate() && m_autoUpdate)
            m_updater.check();
    });
    m_updateTimer.start(5000);
    m_calm = m_settings.value("calm", false).toBool();
    for (const auto &p : m_settings.value("recent").toStringList())
        if (QFileInfo::exists(p))
            m_recent << p;
    m_printerId = m_settings.value("printer", "kobra-s1").toString();
    if (!m_library.printer(m_printerId))
        m_printerId = m_library.printers().first().id;
    refit();
    setupWorkshop();
    loadSlots();
    setRecipe("alltag");
    updateBed();

    connect(&m_scene, &Scene::changed, this, &App::invalidate);
    connect(&m_engine, &Engine::failed, this, [this](const QString &m, const QString &d) {
        m_slicing = false;
        emit sliceChanged();
        emit sliceFailed(m, d);
    });
    connect(&m_engine, &Engine::finished, this, [this](const QByteArray &g, const QStringList &warnings) {
        // Vorschau im Hintergrund bauen, damit die Oberflaeche fluessig bleibt.
        struct Result { GCodeDoc doc; ToolpathGeometry::Buffers buffers; SliceStats stats; QVector<double> roles; };
        const int generation = m_generation;
        const auto heat = m_engine.heat();
        QVector<float> warmth; // 0 = Raumluft, 1 = so weich, dass die Schicht verlaeuft
        for (const auto &l : heat.layers)
            warmth << float((l.surface - 25) / (heat.firm + 10 - 25));
        QtConcurrent::run([g, warmth] {
            Result r;
            r.doc = GCodeDoc::parse(g);
            r.buffers = ToolpathGeometry::build(r.doc, warmth);
            r.stats = SliceStats::parse(g);
            r.roles.fill(0, GCodeDoc::RoleCount);
            double all = 0;
            for (const auto &s : r.doc.segments) {
                const double t = (s.b - s.a).length() / qMax(1.f, s.feed);
                r.roles[s.role] += t;
                all += t;
            }
            for (auto &v : r.roles)
                v /= qMax(1e-9, all);
            return r;
        }).then(this, [this, g, warnings, generation, heat](const Result &r) {
            if (!m_slicing || generation != m_generation)
                return;
            m_slicing = false;
            if (r.doc.segments.isEmpty()) {
                emit sliceChanged();
                emit sliceFailed(QStringLiteral("Das Modell ist zu flach oder zu dünn zum Drucken."), {});
                return;
            }
            m_gcode = m_plain = g;
            m_gramsPer = r.stats.gramsPer;
            m_logged = false;
            if (m_trial)
                m_pauses.clear();
            m_doc = r.doc;
            writePauses();
            m_toolpath.setBuffers(r.buffers);
            m_stale = false;
            m_stats = {{"seconds", r.stats.seconds}, {"grams", r.stats.grams}, {"meters", r.stats.meters},
                       {"changes", r.stats.changes}, {"layers", r.doc.layers()}, {"maxFeed", r.doc.maxFeed},
                       {"title", m_title}, {"warnings", warnings}, {"roles", QVariant::fromValue(r.roles)},
                       {"changeSeconds", r.stats.changes * lib().machine["machine_load_filament_time"].toString().toDouble()},
                       {"changeMeasured", m_printerId == "kobra-s1"}};
            // Fuer die Kurven neben dem Schichtregler: [Duese, Luft, Schicht, Sekunden, Fluss] je Schicht
            QVariantList rows;
            for (const auto &l : heat.layers)
                rows << QVariant(QVariantList{l.nozzle, l.fan, l.surface, l.seconds, l.flow});
            m_stats["heat"] = rows;
            m_stats["firm"] = heat.firm;
            m_stats["heatLow"] = heat.coolest;
            m_stats["heatHigh"] = heat.hottest;
            m_stats["cooling"] = heat.added;
            emit sliceChanged();
            emit sliceDone();
        });
    });
    connect(&m_uploader, &Uploader::progress, this, [this](double v) {
        m_progress = v;
        emit sendingChanged();
    });
    connect(&m_uploader, &Uploader::done, this, [this](bool ok, const QString &msg) {
        const bool testing = m_testing;
        m_sending = m_testing = false;
        emit sendingChanged();
        emit toast(msg, ok);
        if (ok && !testing) {
            logPrint();
            emit sent(m_print);
        }
    });
}

// --- Drucker und Material ----------------------------------------------------
QVariantList App::printers() const
{
    QVariantList l;
    for (const auto &p : m_library.printers())
        l << p.info.toVariantMap();
    return l;
}

QVariantMap App::printer() const { return lib().info.toVariantMap(); }

QVariantMap App::describe(const QJsonObject &m) const
{
    auto v = m.toVariantMap();
    const auto t = tuning(m["id"].toString());
    v["tuned"] = t;
    if (!t.isEmpty()) {
        auto values = v["values"].toMap();
        for (auto it = t.begin(); it != t.end(); ++it)
            values[it.key()] = it.value();
        v["values"] = values;
        v["origin"] = "measured";
    }
    return v;
}

QVariantList App::materials() const
{
    QVariantList l;
    QVariantList unfit; // Unpassendes ans Ende
    for (const auto &m : lib().materials)
        (m.toObject()["level"] == "no" ? unfit : l) << describe(m.toObject());
    return l + unfit;
}

QVariantList App::recipes() const { return ownRecipes() + lib().recipes.toVariantList(); }

QVariantList App::slotList() const
{
    QVariantList l;
    for (const auto &s : m_slots) {
        auto m = describe(lib().material(s.materialId));
        m["color"] = s.color;
        l << m;
    }
    return l;
}

Slot App::makeSlot(const QString &id, const QColor &color) const
{
    return {id, color, tuning(id)};
}

void App::loadSlots()
{
    m_slots.clear();
    const int max = lib().info["slots"].toInt();
    for (const auto &v : m_settings.value("slots/" + m_printerId).toList()) {
        const auto m = v.toMap();
        if (m_slots.size() < max)
            m_slots << makeSlot(material(lib(), m["material"].toString()), QColor(m["color"].toString()));
    }
    if (m_slots.isEmpty())
        m_slots << makeSlot(material(lib(), {}), QColor(Palette[0]));
}

void App::saveSlots()
{
    QVariantList l;
    for (const auto &s : m_slots)
        l << QVariantMap{{"material", s.materialId}, {"color", s.color.name()}};
    m_settings.setValue("slots/" + m_printerId, l);
    emit slotsChanged();
    updateBed();
    invalidate();
}

void App::updateBed()
{
    const auto bed = lib().info["bed"].toArray();
    m_scene.setBed({bed[0].toDouble(), bed[1].toDouble()}, float(lib().info["height"].toDouble()), m_slots.size() > 1);
    m_scene.limitSlots(int(m_slots.size()));
}

void App::clearResult()
{
    stopRace();
    m_race.clear();
    emit raceChanged();
    m_gcode.clear();
    m_plain.clear();
    m_pauses.clear();
    emit pausesChanged();
}

void App::refit()
{
    const auto h = m_settings.value("hardware/" + m_printerId).toMap();
    m_hardware = Rig::checked({h["nozzle"].toDouble(), h["tip"].toString(), h["plate"].toString()}, m_printerId);
    m_fit = Rig::fit(*m_library.printer(m_printerId), m_hardware);
}

QVariantMap App::hardware() const
{
    const auto list = [](const QVector<Rig::Kind> &kinds) {
        QVariantList l;
        for (const auto &k : kinds)
            l << QVariantMap{{"id", k.id}, {"name", k.name}, {"line", k.line}};
        return l;
    };
    QVariantList sizes;
    for (const double d : Rig::nozzles())
        sizes << d;
    const auto l = lib().info["layers"].toArray();
    return {{"nozzle", m_hardware.nozzle}, {"tip", m_hardware.tip}, {"plate", m_hardware.plate}, {"sizes", sizes},
            {"tips", list(Rig::tips())}, {"plates", list(Rig::plates())}, {"width", lib().process["outer_wall_line_width"].toString().toDouble()},
            {"thin", l.first().toDouble()}, {"thick", l.last().toDouble()}};
}

void App::setHardware(double nozzle, const QString &tip, const QString &plate)
{
    const auto h = Rig::checked({nozzle, tip, plate}, m_printerId);
    if (h == m_hardware)
        return;
    cancelSlice();
    clearResult();
    const double scale = h.nozzle / m_hardware.nozzle;
    m_settings.setValue("hardware/" + m_printerId, QVariantMap{{"nozzle", h.nozzle}, {"tip", h.tip}, {"plate", h.plate}});
    refit();
    for (auto &s : m_slots)
        s.tuned = tuning(s.materialId);
    emit printerChanged();
    emit slotsChanged();
    // Das Rezept bleibt, nur feste Werte und Schichthoehe wandern mit der Duese.
    const auto r = lib().recipe(m_recipeId);
    if (!r.isEmpty())
        m_recipe.fixed = r["fixed"].toObject();
    double wanted = m_recipe.layer * scale, best = 1e9;
    for (const auto &v : lib().info["layers"].toArray())
        if (qAbs(v.toDouble() - wanted) < qAbs(best - wanted) - 1e-6)
            best = v.toDouble();
    setLayer(best);
}

QString App::tuningPath(const QString &id) const
{
    // Messwerte gelten nur fuer die Duese, mit der sie gemessen wurden.
    const auto s = Rig::stock(m_printerId);
    const bool same = qAbs(s.nozzle - m_hardware.nozzle) < 1e-3 && s.tip == m_hardware.tip;
    return "tuning/" + m_printerId + (same ? QString() : "@" + QString::number(m_hardware.nozzle) + "-" + m_hardware.tip) + "/" + id;
}

QVariantMap App::tuning(const QString &id) const
{
    auto t = m_settings.value(tuningPath(id)).toMap();
    // Eine gemessene Betttemperatur gehoert zu ihrer Platte, alte Werte zur mitgelieferten.
    const auto plate = t.contains("plate") ? t.take("plate").toString() : Rig::stock(m_printerId).plate;
    if (plate != m_hardware.plate && t.contains("bed"))
        t.remove("bed");
    return t;
}

void App::storeTuning(const QString &id, QVariantMap t, bool bed)
{
    const auto old = m_settings.value(tuningPath(id)).toMap();
    if (bed || t.contains("bed"))
        t["plate"] = m_hardware.plate;
    else if (old.contains("bed")) { // Wert einer anderen Platte behalten
        t["bed"] = old["bed"];
        t["plate"] = old.value("plate", Rig::stock(m_printerId).plate);
    }
    m_settings.setValue(tuningPath(id), t);
}

void App::setPrinter(const QString &id)
{
    if (id == m_printerId || !m_library.printer(id))
        return;
    cancelSlice();
    clearResult();
    m_printerId = id;
    m_settings.setValue("printer", id);
    refit();
    loadSlots();
    unwatchPrinter();
    m_recipe.manual.clear();
    emit printerChanged();
    emit slotsChanged();
    setRecipe(lib().recipe(m_recipeId).isEmpty() ? "alltag" : m_recipeId);
    updateBed();
}

void App::setSlotMaterial(int i, const QString &id)
{
    if (i < 0 || i >= m_slots.size() || lib().material(id).isEmpty())
        return;
    m_slots[i] = makeSlot(id, m_slots[i].color);
    saveSlots();
}

void App::setSlotColor(int i, const QColor &c)
{
    if (i < 0 || i >= m_slots.size() || !c.isValid())
        return;
    m_slots[i].color = c;
    saveSlots();
}

void App::addSlot()
{
    if (m_slots.size() >= lib().info["slots"].toInt())
        return;
    m_slots << makeSlot(m_slots.last().materialId, QColor(Palette[m_slots.size() % Palette.size()]));
    saveSlots();
}

void App::removeSlot(int i)
{
    if (m_slots.size() < 2 || i < 0 || i >= m_slots.size())
        return;
    // Modelle behalten ihre Farbe, wenn davor eine Spule verschwindet.
    m_scene.dropSlot(i);
    m_slots.removeAt(i);
    saveSlots();
}

QVector<int> App::matchColours(QVector<Mesh> *meshes, const QVector<QColor> &palette)
{
    QMap<int, double> area; // Farbe der Datei -> bemalte Flaeche
    for (const auto &m : std::as_const(*meshes))
        for (qsizetype i = 0; i < m.paint.size(); ++i)
            area[m.paint[i]] += double(QVector3D::crossProduct(m.v[i * 3 + 1] - m.v[i * 3], m.v[i * 3 + 2] - m.v[i * 3]).length());
    if (area.size() < 2)
        return {};
    const int max = lib().info["slots"].toInt();
    if (max < 2) {
        for (auto &m : *meshes)
            m.paint.clear();
        emit toast(QStringLiteral("Die Datei ist bunt. Der %1 hat nur eine Spule, deshalb liegt sie hier einfarbig.").arg(lib().info["short"].toString()), false);
        return {};
    }
    auto colours = area.keys();
    std::sort(colours.begin(), colours.end(), [&](int a, int b) { return area[a] > area[b]; });
    const auto tint = [&](int c) {
        const auto q = palette.value(c - 1);
        return q.isValid() ? q : QColor(Palette[(c - 1) % Palette.size()]);
    };
    const auto apart = [](const QColor &a, const QColor &b) {
        const double r = a.red() - b.red(), g = a.green() - b.green(), l = a.blue() - b.blue();
        return std::sqrt(.3 * r * r + .59 * g * g + .11 * l * l);
    };
    QMap<int, int> to; // Farbe der Datei -> Spule
    QSet<int> taken;
    auto open = colours.mid(0, max);
    // Passende Paare zuerst. Was uebrig bleibt, bekommt eine neue Spule, solange Platz ist.
    while (!open.isEmpty()) {
        double best = 1e9;
        int colour = -1, slot = -1;
        for (int c : std::as_const(open))
            for (int s = 0; s < m_slots.size(); ++s)
                if (const double d = apart(tint(c), m_slots[s].color); !taken.contains(s) && d < best) {
                    best = d;
                    colour = c;
                    slot = s;
                }
        const bool full = open.size() > max - m_slots.size();
        if (slot < 0 || (best > 28 && !full)) {
            colour = open.first();
            slot = int(m_slots.size());
            m_slots << makeSlot(m_slots.last().materialId, tint(colour));
        }
        to[colour] = slot;
        taken << slot;
        open.removeOne(colour);
    }
    for (int c : std::as_const(colours))
        if (!to.contains(c)) // mehr Farben als Spulen: die aehnlichste nehmen
            to[c] = *std::min_element(taken.cbegin(), taken.cend(), [&](int a, int b) {
                return apart(tint(c), m_slots[a].color) < apart(tint(c), m_slots[b].color); });
    saveSlots();
    QVector<int> out;
    for (auto &m : *meshes) {
        QMap<int, double> share;
        for (qsizetype i = 0; i < m.paint.size(); ++i) {
            m.paint[i] = quint8(to[m.paint[i]] + 1);
            share[m.paint[i]] += double(QVector3D::crossProduct(m.v[i * 3 + 1] - m.v[i * 3], m.v[i * 3 + 2] - m.v[i * 3]).length());
        }
        int base = 1; // die groesste Flaeche gibt dem Teil seine Farbe
        for (auto it = share.cbegin(); it != share.cend(); ++it)
            if (it.value() > share.value(base))
                base = it.key();
        for (auto &c : m.paint)
            if (c == base)
                c = 0;
        out << base - 1;
    }
    emit toast(colours.size() > max ? QStringLiteral("Die Datei hat %1 Farben, eingelegt sind höchstens %2. Ähnliche Farben hat Lamina zusammengelegt.").arg(colours.size()).arg(max)
                                    : QStringLiteral("%1 Farben aus der Datei übernommen. Beim Material siehst du, welche Spule welche druckt.").arg(colours.size()), colours.size() <= max);
    return out;
}

// --- Rezept --------------------------------------------------------------------
void App::setRecipe(const QString &id)
{
    for (const auto &v : ownRecipes()) {
        const auto o = v.toMap();
        if (o["id"] != id)
            continue;
        m_recipeId = id;
        m_recipe.speed = o["speed"].toDouble();
        m_recipe.beauty = o["beauty"].toDouble();
        m_recipe.strength = o["strength"].toDouble();
        setLayer(o["layer"].toDouble());
        m_recipe.supports = o["supports"].toBool();
        m_recipe.brim = o["brim"].toBool();
        m_recipe.fixed = QJsonObject::fromVariantMap(o["fixed"].toMap());
        m_recipe.manual.clear();
        const auto manual = o["manual"].toMap();
        for (auto it = manual.begin(); it != manual.end(); ++it)
            m_recipe.manual[it.key()] = it.value().toString();
        emit recipeChanged();
        invalidate();
        return;
    }
    const auto r = lib().recipe(id);
    if (r.isEmpty())
        return;
    m_recipeId = id;
    const auto mix = r["mix"].toArray();
    m_recipe.speed = mix[0].toDouble();
    m_recipe.beauty = mix[1].toDouble();
    m_recipe.strength = mix[2].toDouble();
    m_recipe.layer = r["layer"].toDouble();
    m_recipe.fixed = r["fixed"].toObject();
    m_recipe.manual.clear();
    emit recipeChanged();
    invalidate();
}

void App::restoreRecipe(const Kept &k)
{
    m_recipeId = k.first;
    m_recipe = k.second;
    emit recipeChanged();
    invalidate();
}

void App::newsSeen() { m_settings.setValue("newsSeen", version()); }

void App::setWelcomed(bool on)
{
    m_welcomed = on;
    m_settings.setValue("welcomed", on);
    emit prefsChanged();
}

void App::setMix(double a, double b, double c)
{
    a = qMax(0., a); b = qMax(0., b); c = qMax(0., c);
    const double s = a + b + c;
    if (s <= 0 || !qIsFinite(s))
        return;
    m_recipe.speed = a / s;
    m_recipe.beauty = b / s;
    m_recipe.strength = c / s;
    emit recipeChanged();
    invalidate();
}

void App::setLayer(double mm)
{
    const auto l = lib().info["layers"].toArray();
    m_recipe.layer = qBound(l.first().toDouble(), mm, l.last().toDouble());
    emit recipeChanged();
    invalidate();
}

void App::setSupports(bool on) { m_recipe.supports = on; emit recipeChanged(); invalidate(); }
void App::setBrim(bool on) { m_recipe.brim = on; emit recipeChanged(); invalidate(); }

void App::setFlushMultiplier(double v)
{
    m_recipe.flushMultiplier = qBound(.6, v, 2.);
    emit recipeChanged();
    invalidate();
}

QVariantMap App::recipe() const
{
    auto r = lib().recipe(m_recipeId).toVariantMap();
    for (const auto &o : ownRecipes())
        if (o.toMap()["id"] == m_recipeId)
            r = o.toMap();
    const auto v = Recipe::blend(lib(), m_recipe);
    const auto now = [&](const char *key) { return v.contains(key) ? v[key] : lib().process[QLatin1String(key)].toString(setting(key)->def); };
    return {{"id", m_recipeId}, {"own", r["own"].toBool()}, {"ironing", now("ironing_type") != "no ironing"},
            {"fuzzy", now("fuzzy_skin") != "none"}, {"scarf", now("seam_slope_type") != "none"},
            {"pattern", now("sparse_infill_pattern")}, {"name", r["name"].toString()}, {"line", r["line"].toString()},
            {"speed", m_recipe.speed}, {"beauty", m_recipe.beauty}, {"strength", m_recipe.strength},
            {"layer", m_recipe.layer}, {"supports", m_recipe.supports}, {"brim", m_recipe.brim},
            {"flush", m_recipe.flushMultiplier}, {"manualCount", m_recipe.manual.size()},
            {"walls", v["wall_loops"]}, {"infill", v["sparse_infill_density"]}, {"outer", v["outer_wall_speed"]},
            {"spiral", v.value("spiral_mode") == "1"},
            {"slopes", v.value("lamina_slopes", "1").toInt()}, {"adaptive", v.value("lamina_adaptive") == "1"}};
}

QVariantList App::settingList() const
{
    const auto v = Recipe::blend(lib(), m_recipe);
    QVariantList l;
    for (const auto &s : settings()) {
        QVariantList options;
        for (const auto &o : QString::fromUtf8(s.options).split('|', Qt::SkipEmptyParts))
            options << QVariantMap{{"value", o.section('=', 0, 0)}, {"name", o.section('=', 1)}};
        QString value = v.contains(s.key) ? v[s.key] : lib().process[QLatin1String(s.key)].toString(s.def);
        if (options.isEmpty())
            value.remove('%');
        l << QVariantMap{{"key", s.key}, {"label", s.label}, {"unit", s.unit}, {"group", s.group}, {"value", value},
                         {"manual", m_recipe.manual.contains(s.key)}, {"min", s.min}, {"max", s.max},
                         {"options", options}, {"help", s.help}};
    }
    return l;
}

bool App::setManual(const QString &key, const QString &text)
{
    const auto *s = setting(key);
    if (!s)
        return false;
    if (*s->options) {
        const auto o = '|' + QString::fromUtf8(s->options);
        if (text.contains('|') || !o.contains('|' + text + '='))
            return false;
        m_recipe.manual[key] = text;
    } else {
        bool ok;
        const double v = QString(text).replace(',', '.').toDouble(&ok);
        if (!ok || v < s->min || v > s->max) {
            emit toast(QStringLiteral("%1: erlaubt sind %2 bis %3.").arg(s->label).arg(s->min).arg(s->max), false);
            emit recipeChanged();
            return false;
        }
        m_recipe.manual[key] = QString::number(v) + (QLatin1String(s->unit) == "%" ? "%" : "");
    }
    emit recipeChanged();
    invalidate();
    return true;
}

void App::clearManual(const QString &key)
{
    if (key.isEmpty())
        m_recipe.manual.clear();
    else
        m_recipe.manual.remove(key);
    emit recipeChanged();
    invalidate();
}

// --- Dateien ----------------------------------------------------------------
void App::open(const QList<QUrl> &urls)
{
    for (const auto &u : urls) {
        const QString path = u.isLocalFile() ? u.toLocalFile() : u.toString();
        if (path.endsWith(".lamina", Qt::CaseInsensitive)) {
            openProject(path);
            continue;
        }
        struct Loaded { QVector<Mesh> meshes; QString error; Mesh::Extras extras; };
        QtConcurrent::run([path] {
            Loaded l;
            l.meshes = Mesh::load(path, &l.error, &l.extras);
            return l;
        }).then(this, [this, path](const Loaded &l) {
            if (!l.error.isEmpty()) {
                emit toast(l.error, false);
                return;
            }
            auto meshes = l.meshes;
            const auto spools = matchColours(&meshes, l.extras.palette);
            m_scene.add(meshes, spools);
            if (l.extras.leftOut)
                emit toast(QStringLiteral("Hilfskörper wie Modifikatoren oder Aussparungen hat Lamina weggelassen."), false);
            m_recent.removeAll(path);
            m_recent.prepend(path);
            m_recent = m_recent.mid(0, 6);
            m_settings.setValue("recent", m_recent);
            emit recentChanged();
            if (!m_scene.allFit())
                emit toast(QStringLiteral("Passt nicht ganz auf die Platte. Verkleinern oder drehen hilft."), false);
        });
    }
}

void App::openSample()
{
    QString error;
    m_scene.add(Mesh::load(":/samples/lamina-turm.stl", &error));
}

bool App::exportTo(const QUrl &url)
{
    QSaveFile f(url.toLocalFile());
    const bool ok = sliced() && f.open(QIODevice::WriteOnly) && f.write(m_gcode) == m_gcode.size() && f.commit();
    emit toast(ok ? QStringLiteral("Gespeichert: %1").arg(QFileInfo(url.toLocalFile()).fileName())
                  : QStringLiteral("Speichern ging nicht: %1").arg(f.errorString()), ok);
    if (ok)
        logPrint();
    return ok;
}

QString App::suggestedName() const
{
    QString n = m_stats.value("title").toString().toLower();
    n.replace("ä", "ae").replace("ö", "oe").replace("ü", "ue").replace("ß", "ss");
    n.replace(QRegularExpression("[^a-z0-9]+"), "-");
    n = n.mid(0, 40);
    while (n.startsWith('-')) n.remove(0, 1);
    while (n.endsWith('-')) n.chop(1);
    return (n.isEmpty() ? QStringLiteral("lamina") : n) + "_" + m_printerId + ".gcode";
}

// --- Slicen -------------------------------------------------------------------
void App::invalidate()
{
    if (m_stale)
        return;
    m_stale = true;
    emit sliceChanged();
}

SliceJob App::job() const
{
    SliceJob j{&lib(), m_recipe, m_slots, {}, {}, {}, {}};
    for (const auto &it : m_scene.items())
        j.objects.append({it.mesh.get(), it.transform(), qBound(0, it.slot, int(m_slots.size()) - 1), it.params,
                          it.zone.to > it.zone.from ? QVector<Zone>{it.zone} : QVector<Zone>{}});
    return j;
}

void App::run(SliceJob j, const QString &title)
{
    QVector<Thumbnail::Part> parts;
    QVector<QColor> spools;
    for (const auto &s : std::as_const(j.slots_))
        spools << s.color;
    for (const auto &o : std::as_const(j.objects))
        parts.append({o.mesh, o.transform, j.slots_[o.slot].color, spools});
    const auto sizes = m_printerId == "kobra-s1" ? QVector<QSize>{{230, 110}} : QVector<QSize>{{220, 124}, {640, 480}};
    for (const auto &s : sizes) {
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        Thumbnail::render(parts, s).save(&b, "PNG");
        j.pngs << png;
        j.pngSizes << s;
    }
    ++m_generation;
    m_title = title;
    m_slicing = true;
    m_trial = !j.tower.kind.isEmpty() || title.startsWith("Fluss");
    emit sliceChanged();
    m_engine.start(j);
}

void App::slice()
{
    if (m_scene.count() == 0) {
        emit toast(QStringLiteral("Leg zuerst ein Modell auf die Platte."), false);
        return;
    }
    if (!m_scene.allFit()) {
        emit sliceFailed(QStringLiteral("Ein Modell ragt über den Druckraum hinaus."), {});
        return;
    }
    run(job(), m_scene.items().first().name);
}

void App::cancelSlice()
{
    if (!m_slicing)
        return;
    ++m_generation;
    m_engine.cancel();
    m_slicing = false;
    emit sliceChanged();
}

// --- Kalibrieren ----------------------------------------------------------------
QVariantMap App::calibration(const QString &kind) const
{
    const auto v = describe(lib().material(m_slots[0].materialId))["values"].toMap();
    if (kind == "temp") {
        // Von heiss nach kalt, damit untere Stufen sicher haften.
        const double top = qMin(lib().info["maxNozzle"].toDouble(), qRound((v["nozzle"].toDouble() + 15) / 5) * 5.);
        return {{"start", top}, {"step", -5}, {"bands", 8}, {"band", 8.}, {"current", v["nozzle"]}};
    }
    if (kind == "pa") {
        const double c = v["pa"].toDouble();
        const double digits = c > .1 ? 100 : 1000;
        return {{"start", qRound(c * .4 * digits) / digits}, {"step", qRound(c * .13 * digits) / digits},
                {"bands", 10}, {"band", 5.}, {"current", c}, {"possible", c > 0}};
    }
    if (kind == "skin")
        return {{"start", .5}, {"step", .3}, {"bands", 5}, {"band", 16.}, {"current", m_slots[0].tuned.value("skin", 1.)}};
    return {{"width", lib().process["outer_wall_line_width"].toString().toDouble()}, {"current", v["ratio"]}};
}

void App::sliceCalibration(const QString &kind)
{
    if (m_slicing)
        return;
    const auto c = calibration(kind);
    SliceJob j{&lib(), {}, {m_slots[0]}, {}, {}, {}, {}};
    j.recipe.layer = lib().recipe("alltag")["layer"].toDouble(.2);
    Mesh mesh; // die Engine schreibt es sofort als Datei weg
    QString title;
    if (kind == "temp") {
        // Jede Stufe: Platte ueber zwei Pfeilern. Zeigt Bruecken, Faeden und Glanz.
        mesh = {"Temperaturturm", {}};
        const auto part = [&mesh](float x, float z, float w, float h) {
            auto b = Mesh::box({}, w, 12, h);
            for (auto &p : b.v)
                p += QVector3D(x, 0, z);
            mesh.v += b.v;
        };
        for (int i = 0; i < c["bands"].toInt(); ++i) {
            const float z = float(i) * 8;
            part(0, z, 34, 1.6f);
            part(0, z + 1.6f, 9, 6.4f);
            part(25, z + 1.6f, 9, 6.4f);
        }
        title = "Temperaturturm";
        j.tower = {"temp", c["start"].toDouble(), c["step"].toDouble(), c["band"].toDouble()};
        j.recipe.fixed = {{"brim_type", "outer_only"}, {"brim_width", "5"}};
        // Die erste Schicht beginnt in Starttemperatur.
        j.slots_[0].tuned["nozzle"] = c["start"].toDouble();
    } else if (kind == "pa") {
        if (!c["possible"].toBool()) {
            emit toast(QStringLiteral("Für dieses Material nutzt der Drucker keinen Pressure Advance."), false);
            return;
        }
        mesh = Mesh::box("Pressure-Advance-Turm", 50, 50, 50);
        title = mesh.name;
        j.tower = {"pa", c["start"].toDouble(), c["step"].toDouble(), c["band"].toDouble()};
        j.recipe.speed = 1;
        j.recipe.beauty = j.recipe.strength = 0;
        j.recipe.fixed = {{"wall_loops", "2"}, {"sparse_infill_density", "0%"}, {"top_shell_layers", "0"},
                          {"top_shell_thickness", "0"}, {"seam_position", "back"}};
    } else if (kind == "skin") {
        // Fuenf Rampen nebeneinander, von links nach rechts mit immer mehr Material.
        mesh = Shape::ramp(float(c["band"].toDouble()), c["bands"].toInt());
        title = mesh.name;
        j.tower = {"skin", c["start"].toDouble(), c["step"].toDouble(), c["band"].toDouble()};
        j.recipe.beauty = 1;
        j.recipe.speed = j.recipe.strength = 0;
        j.recipe.fixed = {{"lamina_slopes", "2"}};
    } else {
        mesh = Mesh::box("Fluss-Wandwürfel", 40, 40, 25);
        title = mesh.name;
        j.recipe.fixed = {{"spiral_mode", "1"}, {"wall_loops", "1"}, {"top_shell_layers", "0"},
                          {"sparse_infill_density", "0%"}, {"detect_thin_wall", "0"}, {"outer_wall_speed", "60"}};
    }
    QVector3D lo, hi;
    mesh.bounds(&lo, &hi);
    const auto bed = lib().info["bed"].toArray();
    QMatrix4x4 m;
    m.translate(float(bed[0].toDouble() / 2) - hi.x() / 2, float(bed[1].toDouble() / 2) - hi.y() / 2, 0);
    j.objects.append({&mesh, m, 0, {}, {}});
    j.recipe.manual["lamina_thermo"] = "0"; // Messungen brauchen feste Werte
    run(j, title);
}

void App::saveTuning(const QString &key, double value)
{
    static const QHash<QString, QPair<double, double>> range{
        {"nozzle", {150, 320}}, {"bed", {0, 120}}, {"fanMin", {0, 100}}, {"fanMax", {0, 100}}, {"pa", {0, 2}}, {"ratio", {.5, 1.5}}, {"skin", {.2, 3}}, {"maxFlow", {.02, 60}}};
    const auto it = range.find(key);
    if (it == range.end() || !(value >= it->first && value <= it->second)
        || (key == "nozzle" && value > lib().info["maxNozzle"].toDouble())) {
        emit toast(QStringLiteral("Dieser Wert ist unplausibel und wurde nicht gespeichert."), false);
        return;
    }
    const QString id = m_slots[0].materialId;
    auto t = tuning(id);
    t[key] = value;
    storeTuning(id, t, key == "bed");
    for (auto &s : m_slots)
        if (s.materialId == id)
            s.tuned = t;
    emit slotsChanged();
    emit printerChanged();
    invalidate();
    emit toast(QStringLiteral("Gemerkt. Dieses Material druckt ab jetzt mit deinem Messwert."), true);
}

void App::clearTuning()
{
    const QString id = m_slots[0].materialId;
    m_settings.remove(tuningPath(id));
    for (auto &s : m_slots)
        if (s.materialId == id)
            s.tuned.clear();
    emit slotsChanged();
    emit printerChanged();
    invalidate();
}

// --- Vorschau -----------------------------------------------------------------
double App::progressAtLayer(int layer) const
{
    if (m_doc.segments.isEmpty())
        return 0;
    const int next = layer + 1;
    const double end = next < m_doc.layerStart.size() ? m_doc.layerStart[next] : m_doc.segments.size();
    return end / double(m_doc.segments.size());
}

int App::layerAt(double t) const
{
    if (m_doc.segments.isEmpty())
        return 0;
    return m_doc.segments[qBound<qsizetype>(0, qsizetype(t * m_doc.segments.size()) - 1, m_doc.segments.size() - 1)].layer;
}

QVector3D App::nozzleAt(double t) const
{
    if (m_doc.segments.isEmpty())
        return {};
    const double k = qBound(0., t * m_doc.segments.size(), m_doc.segments.size() - 1e-6);
    const auto &s = m_doc.segments[qsizetype(k)];
    return s.a + (s.b - s.a) * float(k - qFloor(k));
}

// --- Drucken ---------------------------------------------------------------------
QString App::savedHost() const { return m_settings.value("host/" + m_printerId).toString(); }

void App::testPrinter(const QString &host, const QString &secret)
{
    if (m_sending)
        return;
    m_settings.setValue("host/" + m_printerId, host.trimmed());
    m_sending = m_testing = true;
    m_progress = 0;
    emit sendingChanged();
    m_uploader.test(lib().info["link"].toString(), host, secret);
}

void App::sendToPrinter(const QString &host, const QString &secret, bool print)
{
    if (!sliced() || m_stale || m_sending)
        return;
    m_settings.setValue("host/" + m_printerId, host.trimmed());
    m_sending = true;
    m_print = print;
    m_progress = 0;
    emit sendingChanged();
    m_uploader.send(lib().info["link"].toString(), host, secret, suggestedName(), m_gcode, print);
}

void App::setExpert(bool on) { m_expert = on; m_settings.setValue("expert", on); emit prefsChanged(); }
void App::setCalm(bool on) { m_calm = on; m_settings.setValue("calm", on); emit prefsChanged(); }

// --- Updates --------------------------------------------------------------------
bool App::canUpdate() const
{
#ifdef Q_OS_WIN
    // Den Deinstaller gibt es nur nach einer echten Installation.
    return QFileInfo::exists(QCoreApplication::applicationDirPath() + "/unins000.exe");
#else
    return false;
#endif
}

void App::setAutoUpdate(bool on)
{
    m_autoUpdate = on;
    m_settings.setValue("autoUpdate", on);
    if (on)
        m_updateTimer.start(500);
    emit prefsChanged();
}

void App::restartForUpdate()
{
    m_restart = true;
    QCoreApplication::quit();
}

void App::installUpdate()
{
    if (canUpdate() && (m_autoUpdate || m_restart) && !updateReady().isEmpty())
        m_updater.install(m_restart);
}
