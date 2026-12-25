// Alles rund ums Slicen: Formen, Projekte, eigene Rezepte, Rennen, Pausen, Lager, Logbuch, Doktor, Live-Anzeige.
#include "App.h"
#include "core/Project.h"
#include "core/Settings.h"
#include "core/Thumbnail.h"
#include "core/Shape.h"

#include <QBuffer>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QtConcurrent>
#include <QtMath>

namespace {
QJsonObject text(const QMap<QString, QString> &m)
{
    QJsonObject o;
    for (auto it = m.begin(); it != m.end(); ++it)
        o[it.key()] = it.value();
    return o;
}

QMap<QString, QString> map(const QJsonObject &o)
{
    QMap<QString, QString> m;
    for (auto it = o.begin(); it != o.end(); ++it)
        m[it.key()] = it.value().toString();
    return m;
}
}

void App::setupWorkshop()
{
    m_spools = m_settings.value("spools").toList();
    m_log = m_settings.value("logbook").toList();
    connect(&m_scene, &Scene::notice, this, &App::toast);
    connect(&m_monitor, &Monitor::updated, this, [this](const QVariantMap &s) {
        m_live = s;
        emit liveChanged();
    });
    connect(&m_monitor, &Monitor::lost, this, [this](const QString &why) {
        m_live.clear();
        emit liveChanged();
        emit toast(why, false);
    });
}

// --- Formen ----------------------------------------------------------------------
void App::addShape(const QString &kind, double size)
{
    const float s = float(qBound(3., size, 240.));
    Mesh m;
    if (kind == "wuerfel") m = Mesh::box("Würfel", s, s, s);
    else if (kind == "zylinder") m = Shape::cylinder(s, s);
    else if (kind == "kegel") m = Shape::cone(s, s);
    else if (kind == "kugel") m = Shape::ball(s);
    else if (kind == "ring") m = Shape::ring(s, s * .7f, s * .2f);
    else if (kind == "haken") m = Shape::hook(s);
    else return;
    m_scene.add({m});
}

void App::addSign(const QString &words, double letter, bool loop, bool twoColours)
{
    const float l = float(qBound(5., letter, 60.)), base = qMax(1.6f, l * .16f), relief = qMax(.8f, l * .08f);
    const auto m = Shape::sign(words, l, base, relief, loop);
    if (m.v.isEmpty()) {
        emit toast(QStringLiteral("Schreib zuerst einen Text."), false);
        return;
    }
    if (twoColours && m_slots.size() < 2)
        addSlot();
    m_scene.add({m});
    if (twoColours && m_slots.size() > 1) // Die Schrift faengt genau ueber der Platte an.
        m_scene.setZone(m_scene.selected(), base, base + relief + 1, {}, 1);
}

// --- Projekte ----------------------------------------------------------------------
bool App::saveProject(const QUrl &url)
{
    Project p;
    QJsonArray items;
    for (const auto &it : m_scene.items()) {
        p.meshes << *it.mesh;
        items.append(QJsonObject{{"name", it.name}, {"rot", QJsonArray{it.rot.scalar(), it.rot.x(), it.rot.y(), it.rot.z()}},
                                 {"scale", it.scale}, {"x", it.x}, {"y", it.y}, {"slot", it.slot}, {"params", text(it.params)},
                                 {"zone", QJsonObject{{"from", it.zone.from}, {"to", it.zone.to}, {"slot", it.zone.slot},
                                                      {"params", text(it.zone.params)}}}});
    }
    QJsonArray spools;
    for (const auto &s : m_slots)
        spools.append(QJsonObject{{"material", s.materialId}, {"color", s.color.name()}});
    p.state = {{"format", 1}, {"meshes", items.size()}, {"printer", m_printerId}, {"items", items}, {"slots", spools},
               {"recipe", QJsonObject{{"id", m_recipeId}, {"speed", m_recipe.speed}, {"beauty", m_recipe.beauty},
                                      {"strength", m_recipe.strength}, {"layer", m_recipe.layer}, {"supports", m_recipe.supports},
                                      {"brim", m_recipe.brim}, {"flush", m_recipe.flushMultiplier}, {"fixed", m_recipe.fixed},
                                      {"manual", text(m_recipe.manual)}}}};
    QString error;
    const bool ok = p.save(url.toLocalFile(), &error);
    emit toast(ok ? QStringLiteral("Projekt gespeichert.") : error, ok);
    return ok;
}

void App::openProject(const QString &path)
{
    struct Loaded { Project p; QString error; };
    QtConcurrent::run([path] {
        Loaded l;
        Project::load(path, &l.p, &l.error);
        return l;
    }).then(this, [this, path](const Loaded &l) {
        const auto &s = l.p.state;
        const auto items = s["items"].toArray();
        if (!l.error.isEmpty() || items.size() != l.p.meshes.size() || !m_library.printer(s["printer"].toString())) {
            emit toast(l.error.isEmpty() ? QStringLiteral("Diese Projektdatei ist beschädigt.") : l.error, false);
            return;
        }
        setPrinter(s["printer"].toString());
        m_slots.clear();
        for (const auto &v : s["slots"].toArray())
            if (m_slots.size() < lib().info["slots"].toInt() && !lib().material(v.toObject()["material"].toString()).isEmpty())
                m_slots << makeSlot(v.toObject()["material"].toString(), QColor(v.toObject()["color"].toString()));
        if (m_slots.isEmpty())
            loadSlots();
        saveSlots();
        const auto r = s["recipe"].toObject();
        setRecipe(lib().recipe(r["id"].toString()).isEmpty() ? "alltag" : r["id"].toString());
        m_recipe.fixed = r["fixed"].toObject();
        m_recipe.manual.clear();
        const auto manual = map(r["manual"].toObject());
        for (auto it = manual.begin(); it != manual.end(); ++it)
            if (setting(it.key()))
                m_recipe.manual[it.key()] = it.value();
        m_recipe.supports = r["supports"].toBool();
        m_recipe.brim = r["brim"].toBool();
        setFlushMultiplier(r["flush"].toDouble(1));
        setLayer(r["layer"].toDouble(.2));
        setMix(r["speed"].toDouble(), r["beauty"].toDouble(), r["strength"].toDouble());
        QVector<Scene::Item> list;
        for (int i = 0; i < items.size(); ++i) {
            const auto o = items[i].toObject(), z = o["zone"].toObject();
            const auto q = o["rot"].toArray();
            Scene::Item it;
            it.name = o["name"].toString();
            it.mesh = std::make_shared<Mesh>(l.p.meshes[i]);
            it.rot = QQuaternion(float(q[0].toDouble(1)), float(q[1].toDouble()), float(q[2].toDouble()), float(q[3].toDouble())).normalized();
            it.scale = float(qBound(.01, o["scale"].toDouble(1), 100.));
            it.x = float(o["x"].toDouble());
            it.y = float(o["y"].toDouble());
            it.slot = qBound(0, o["slot"].toInt(), int(m_slots.size()) - 1);
            it.params = map(o["params"].toObject());
            it.zone = {z["from"].toDouble(), z["to"].toDouble(), qMin(z["slot"].toInt(-1), int(m_slots.size()) - 1), map(z["params"].toObject())};
            list << it;
        }
        m_scene.restore(list);
        for (int i = 0; i < m_scene.count(); ++i)
            emit m_scene.landed(i);
        m_recent.removeAll(path);
        m_recent.prepend(path);
        m_recent = m_recent.mid(0, 6);
        m_settings.setValue("recent", m_recent);
        emit recentChanged();
    });
}

// --- Eigene Rezepte -------------------------------------------------------------------
QVariantList App::ownRecipes() const { return m_settings.value("recipes/" + m_printerId).toList(); }

void App::saveRecipe(const QString &name)
{
    const auto n = name.simplified().left(28);
    if (n.isEmpty())
        return;
    auto l = ownRecipes();
    const QString id = "eigen-" + n.toLower();
    l.removeIf([&](const QVariant &v) { return v.toMap()["id"] == id; });
    l.prepend(QVariantMap{{"id", id}, {"own", true}, {"name", n}, {"line", QStringLiteral("Dein eigenes Rezept.")},
                          {"speed", m_recipe.speed}, {"beauty", m_recipe.beauty}, {"strength", m_recipe.strength},
                          {"layer", m_recipe.layer}, {"supports", m_recipe.supports}, {"brim", m_recipe.brim},
                          {"fixed", m_recipe.fixed.toVariantMap()}, {"manual", text(m_recipe.manual).toVariantMap()}});
    m_settings.setValue("recipes/" + m_printerId, l);
    m_recipeId = id;
    emit printerChanged();
    emit recipeChanged();
    emit toast(QStringLiteral("„%1“ steht jetzt oben in der Liste.").arg(n), true);
}

void App::deleteRecipe(const QString &id)
{
    auto l = ownRecipes();
    if (!l.removeIf([&](const QVariant &v) { return v.toMap()["id"] == id; }))
        return;
    m_settings.setValue("recipes/" + m_printerId, l);
    emit printerChanged();
    if (m_recipeId == id)
        setRecipe("alltag");
}

// --- Rezept-Rennen -----------------------------------------------------------------------
void App::startRace(const QStringList &ids)
{
    stopRace();
    m_race.clear();
    if (m_scene.count() == 0 || !m_scene.allFit()) {
        emit toast(QStringLiteral("Leg zuerst ein passendes Modell auf die Platte."), false);
        emit raceChanged();
        return;
    }
    for (const auto &id : ids.mid(0, 4)) {
        const auto r = lib().recipe(id);
        if (r.isEmpty())
            continue;
        const int lane = int(m_race.size());
        m_race << QVariantMap{{"id", id}, {"name", r["name"].toString()}, {"state", "running"}};
        auto j = job();
        const auto mix = r["mix"].toArray();
        const bool supports = m_recipe.supports, brim = m_recipe.brim;
        j.recipe = {mix[0].toDouble(), mix[1].toDouble(), mix[2].toDouble(), r["layer"].toDouble(), r["fixed"].toObject(), {}};
        j.recipe.supports = supports;
        j.recipe.brim = brim;
        j.recipe.flushMultiplier = m_recipe.flushMultiplier;
        auto e = std::make_unique<Engine>();
        const auto finish = [this, lane](const QVariantMap &more) {
            if (lane >= m_race.size())
                return;
            auto m = m_race[lane].toMap();
            m.insert(more);
            m_race[lane] = m;
            emit raceChanged();
            if (std::none_of(m_race.begin(), m_race.end(), [](const QVariant &v) { return v.toMap()["state"] == "running"; }))
                emit raceFinished();
        };
        connect(e.get(), &Engine::finished, this, [finish](const QByteArray &g, const QStringList &) {
            const auto s = SliceStats::parse(g);
            finish({{"state", "done"}, {"seconds", s.seconds}, {"grams", s.grams}});
        });
        connect(e.get(), &Engine::failed, this, [finish](const QString &, const QString &) { finish({{"state", "failed"}}); });
        m_racers.push_back(std::move(e));
        m_racers.back()->start(j);
    }
    emit raceChanged();
}

void App::stopRace()
{
    for (auto &e : m_racers) {
        e->cancel();
        e.release()->deleteLater();
    }
    m_racers.clear();
}

// --- Pausen --------------------------------------------------------------------------------
QVariantList App::pauses() const
{
    QVariantList l;
    for (const auto &p : m_pauses) {
        int layer = 0;
        while (layer + 1 < m_doc.layerZ.size() && m_doc.layerZ[layer] < p.z - 1e-3)
            ++layer;
        l << QVariantMap{{"z", p.z}, {"color", p.color}, {"layer", layer + 1}};
    }
    return l;
}

void App::addPause(int layer, bool color)
{
    if (!sliced() || layer < 2 || layer > m_doc.layerZ.size()) {
        emit toast(QStringLiteral("Zieh den Regler zuerst auf die Schicht, vor der angehalten werden soll."), false);
        return;
    }
    const double z = m_doc.layerZ[layer - 1];
    for (const auto &p : m_pauses)
        if (qAbs(p.z - z) < 1e-3)
            return;
    m_pauses.append({z, color});
    std::sort(m_pauses.begin(), m_pauses.end(), [](const auto &a, const auto &b) { return a.z < b.z; });
    writePauses();
}

void App::removePause(int i)
{
    if (i < 0 || i >= m_pauses.size())
        return;
    m_pauses.removeAt(i);
    writePauses();
}

void App::writePauses()
{
    // Pausen oberhalb des Modells gibt es nach einer Aenderung nicht mehr.
    const double top = m_doc.layerZ.isEmpty() ? 0 : m_doc.layerZ.last();
    m_pauses.removeIf([top](const auto &p) { return p.z > top + 1e-3; });
    m_gcode = PostProcess::withPauses(m_plain, m_printerId, m_pauses);
    emit pausesChanged();
}

// --- Lager -----------------------------------------------------------------------------------
QVariantList App::spools() const
{
    QVariantList l;
    for (const auto &v : m_spools) {
        auto m = v.toMap();
        const auto mat = lib().material(m["material"].toString());
        m["here"] = !mat.isEmpty();
        m["loaded"] = std::any_of(m_slots.begin(), m_slots.end(), [&](const Slot &s) {
            return s.materialId == m["material"].toString() && s.color == QColor(m["color"].toString());
        });
        l << m;
    }
    return l;
}

int App::spoolFor(const Slot &s) const
{
    for (int i = 0; i < m_spools.size(); ++i) {
        const auto m = m_spools[i].toMap();
        if (m["material"].toString() == s.materialId && QColor(m["color"].toString()) == s.color)
            return i;
    }
    return -1;
}

void App::addSpool(const QString &id, const QColor &color, double grams, double price)
{
    const auto m = lib().material(id);
    if (m.isEmpty() || !color.isValid() || !(grams > 0 && grams <= 10000) || !(price >= 0 && price < 10000))
        return;
    m_spools.prepend(QVariantMap{{"material", id}, {"brand", m["brand"].toString()}, {"name", m["name"].toString()},
                                 {"color", color.name()}, {"total", grams}, {"left", grams}, {"price", price}});
    m_settings.setValue("spools", m_spools);
    emit spoolsChanged();
}

void App::setSpool(int i, double left, double price)
{
    if (i < 0 || i >= m_spools.size() || !qIsFinite(left) || !qIsFinite(price))
        return;
    auto m = m_spools[i].toMap();
    m["left"] = qBound(0., left, m["total"].toDouble());
    m["price"] = qBound(0., price, 9999.);
    m_spools[i] = m;
    m_settings.setValue("spools", m_spools);
    emit spoolsChanged();
}

void App::removeSpool(int i)
{
    if (i < 0 || i >= m_spools.size())
        return;
    m_spools.removeAt(i);
    m_settings.setValue("spools", m_spools);
    emit spoolsChanged();
}

void App::loadSpool(int i, int slot)
{
    if (i < 0 || i >= m_spools.size() || slot < 0 || slot >= m_slots.size())
        return;
    const auto m = m_spools[i].toMap();
    if (lib().material(m["material"].toString()).isEmpty()) {
        emit toast(QStringLiteral("Für dieses Filament gibt es am %1 kein Profil.").arg(lib().info["short"].toString()), false);
        return;
    }
    m_slots[slot] = makeSlot(m["material"].toString(), QColor(m["color"].toString()));
    saveSlots();
    emit spoolsChanged();
}

// --- Logbuch -----------------------------------------------------------------------------------
QVariantMap App::printCost() const
{
    double cost = 0;
    bool priced = false;
    QString low;
    for (int i = 0; i < m_slots.size() && i < m_gramsPer.size(); ++i) {
        const int k = spoolFor(m_slots[i]);
        if (k < 0)
            continue;
        const auto m = m_spools[k].toMap();
        cost += m_gramsPer[i] / m["total"].toDouble() * m["price"].toDouble();
        priced |= m["price"].toDouble() > 0;
        if (m["left"].toDouble() < m_gramsPer[i])
            low = QStringLiteral("%1 %2 reicht nicht: %3 g da, %4 g nötig.").arg(m["brand"].toString(), m["name"].toString())
                      .arg(qRound(m["left"].toDouble())).arg(qCeil(m_gramsPer[i]));
    }
    return {{"cost", priced ? cost : -1.}, {"low", low}};
}

void App::logPrint()
{
    if (m_logged || m_trial)
        return;
    m_logged = true;
    const double cost = printCost()["cost"].toDouble();
    for (int i = 0; i < m_slots.size() && i < m_gramsPer.size(); ++i) {
        const int k = spoolFor(m_slots[i]);
        if (k < 0)
            continue;
        auto m = m_spools[k].toMap();
        m["left"] = qMax(0., m["left"].toDouble() - m_gramsPer[i]);
        m_spools[k] = m;
    }
    m_settings.setValue("spools", m_spools);
    emit spoolsChanged();

    QVector<Thumbnail::Part> parts;
    QVector<QColor> colours;
    for (const auto &s : std::as_const(m_slots))
        colours << s.color;
    for (const auto &it : m_scene.items())
        parts.append({it.mesh.get(), it.transform(), m_slots[qMin(it.slot, int(m_slots.size()) - 1)].color, colours});
    QByteArray png;
    QBuffer b(&png);
    b.open(QIODevice::WriteOnly);
    Thumbnail::render(parts, {160, 160}).save(&b, "PNG");
    m_log.prepend(QVariantMap{{"title", m_stats["title"]}, {"when", QDateTime::currentDateTime().toString(Qt::ISODate)},
                              {"printer", lib().info["short"].toString()}, {"recipe", recipe()["name"]},
                              {"material", slotList().first().toMap()["brand"].toString() + " " + slotList().first().toMap()["name"].toString()},
                              {"seconds", m_stats["seconds"]}, {"grams", m_stats["grams"]}, {"cost", cost},
                              {"rating", ""}, {"image", "data:image/png;base64," + QString::fromLatin1(png.toBase64())}});
    m_log = m_log.mid(0, 200);
    m_settings.setValue("logbook", m_log);
    emit logbookChanged();
}

void App::rateEntry(int i, const QString &rating)
{
    if (i < 0 || i >= m_log.size())
        return;
    auto m = m_log[i].toMap();
    m["rating"] = rating;
    m_log[i] = m;
    m_settings.setValue("logbook", m_log);
    emit logbookChanged();
}

void App::removeEntry(int i)
{
    if (i < 0 || i >= m_log.size())
        return;
    m_log.removeAt(i);
    m_settings.setValue("logbook", m_log);
    emit logbookChanged();
}

// --- Doktor --------------------------------------------------------------------------------------
QVariantList App::remedy(const QString &symptom) const
{
    QVariantList out;
    const auto mat = slotList().first().toMap()["values"].toMap();
    const auto now = settingList();
    // Materialwerte landen im Messwert-Profil, alles andere im Rezept.
    const auto material = [&](const char *key, const QString &label, const QString &unit, double delta, double lo, double hi) {
        const double a = mat[key].toDouble(), b = qBound(lo, a + delta, hi);
        if (qAbs(a - b) > 1e-6)
            out << QVariantMap{{"kind", "material"}, {"key", key}, {"label", label}, {"unit", unit},
                               {"old", QString::number(a, 'g', 4)}, {"new", QString::number(b, 'g', 4)}};
    };
    const auto number = [&](const char *key, double factor, double add) {
        for (const auto &v : now) {
            const auto s = v.toMap();
            if (s["key"] != key)
                continue;
            const double a = s["value"].toDouble();
            double b = qBound(s["min"].toDouble(), a * factor + add, s["max"].toDouble());
            if (b >= 20)
                b = qRound(b / 5) * 5;
            else
                b = qRound(b * 100) / 100.;
            if (qAbs(a - b) > 1e-6)
                out << QVariantMap{{"kind", "recipe"}, {"key", key}, {"unit", s["unit"]}, {"old", QString::number(a)}, {"new", QString::number(b)},
                                   {"label", s["label"].toString() + (s["group"] == "Beschleunigung" ? QStringLiteral(", Beschleunigung") : s["group"] == "Tempo" ? QStringLiteral(", Tempo") : QString())}};
        }
    };
    const auto choice = [&](const char *key, const QString &value) {
        for (const auto &v : now) {
            const auto s = v.toMap();
            if (s["key"] != key || s["value"] == value)
                continue;
            const auto name = [&](const QString &x) {
                for (const auto &o : s["options"].toList())
                    if (o.toMap()["value"] == x)
                        return o.toMap()["name"].toString();
                return x;
            };
            out << QVariantMap{{"kind", "recipe"}, {"key", key}, {"label", s["label"]}, {"unit", ""}, {"value", value},
                               {"old", name(s["value"].toString())}, {"new", name(value)}};
        }
    };
    const double hot = lib().info["maxNozzle"].toDouble(), bed = lib().info["maxBed"].toDouble();
    if (symptom == "faeden") {
        material("nozzle", "Düse", "°C", -5, 170, hot);
    } else if (symptom == "haftung") {
        material("bed", "Bett", "°C", 5, 0, bed);
        number("initial_layer_speed", .6, 0);
        choice("brim_type", "outer_only");
    } else if (symptom == "ecken") {
        choice("brim_type", "outer_only");
        number("brim_width", 1, 3);
        material("bed", "Bett", "°C", 5, 0, bed);
        material("fanMax", "Lüfter", "%", -20, mat["fanMin"].toDouble(), 100);
    } else if (symptom == "fuss") {
        number("elefant_foot_compensation", 1, .1);
        material("bed", "Bett", "°C", -5, 0, bed);
    } else if (symptom == "luecken") {
        material("nozzle", "Düse", "°C", 5, 170, hot);
        material("maxFlow", "Größter Durchfluss", "mm³/s", -mat["maxFlow"].toDouble() * .2, .5, 60);
    } else if (symptom == "geister") {
        number("outer_wall_acceleration", .6, 0);
        number("outer_wall_speed", .7, 0);
    } else if (symptom == "decke") {
        number("top_shell_layers", 1, 2);
        number("sparse_infill_density", 1, 8);
        choice("ironing_type", "topmost");
    } else if (symptom == "risse") {
        material("nozzle", "Düse", "°C", 10, 170, hot);
        material("fanMax", "Lüfter", "%", -30, mat["fanMin"].toDouble(), 100);
        number("wall_loops", 1, 1);
    } else if (symptom == "naht") {
        choice("seam_slope_type", "external");
        choice("seam_position", "back");
    } else if (symptom == "stuetzen") {
        number("support_top_z_distance", 1, .05);
        choice("support_type", "tree(auto)");
    } else if (symptom == "haengen") {
        material("fanMax", "Lüfter", "%", 20, 0, 100);
        number("bridge_speed", .7, 0);
        number("support_threshold_angle", 1, 10);
    } else if (symptom == "masse") {
        number("xy_hole_compensation", 1, .05);
        choice("precise_outer_wall", "1");
    }
    return out;
}

void App::applyRemedy(const QString &symptom)
{
    const auto list = remedy(symptom);
    if (list.isEmpty())
        return;
    const QString id = m_slots[0].materialId;
    auto tuned = tuning(id);
    bool bed = false;
    for (const auto &v : list) {
        const auto m = v.toMap();
        if (m["kind"] == "material") {
            tuned[m["key"].toString()] = m["new"].toDouble();
            bed = bed || m["key"] == "bed";
        } else
            setManual(m["key"].toString(), m.contains("value") ? m["value"].toString() : m["new"].toString());
    }
    if (symptom == "stuetzen" || symptom == "haengen")
        setSupports(true);
    if (!tuned.isEmpty()) {
        storeTuning(id, tuned, bed);
        for (auto &s : m_slots)
            if (s.materialId == id)
                s.tuned = tuned;
    }
    emit slotsChanged();
    emit printerChanged();
    invalidate();
    emit toast(QStringLiteral("Übernommen. Druck am besten erst ein kleines Teil zur Probe."), true);
}

// --- Live ------------------------------------------------------------------------------------------
void App::watchPrinter(const QString &host, const QString &secret)
{
    m_settings.setValue("host/" + m_printerId, host.trimmed());
    m_live = {{"state", "connecting"}};
    emit liveChanged();
    m_monitor.start(lib().info["link"].toString(), host, secret);
}

void App::unwatchPrinter()
{
    m_monitor.stop();
    m_live.clear();
    emit liveChanged();
}

void App::printerCommand(const QString &what)
{
    if (what == "pause" || what == "resume" || what == "stop")
        m_monitor.command(what);
}
