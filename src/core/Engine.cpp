#include "Engine.h"
#include "Analysis.h"
#include "Plate3mf.h"
#include "Shape.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimer>
#include <QtConcurrent>

Engine::Engine(QObject *parent) : QObject(parent) {}
Engine::~Engine() { cancel(); }

QString Engine::find()
{
    const QString app = QCoreApplication::applicationDirPath();
    QStringList c{qEnvironmentVariable("LAMINA_ENGINE")};
#ifdef Q_OS_WIN
    c << app + "/engine/orca-slicer.exe" << qEnvironmentVariable("ProgramFiles") + "/OrcaSlicer/orca-slicer.exe";
#else
    c << app + "/engine/AppRun" << app + "/../engine/AppRun";
#endif
    for (const auto &p : c)
        if (!p.isEmpty() && QFileInfo(p).isFile())
            return QDir::cleanPath(p);
    return {};
}

static bool writeJson(const QString &path, const QJsonObject &o)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)) > 0;
}

void Engine::start(const SliceJob &job)
{
    cancel();
    m_cancelled = false;
    m_job = job;
    const QString exe = find();
    if (exe.isEmpty()) {
        emit failed(QStringLiteral("Die Slicing-Engine fehlt."),
                    QStringLiteral("Lege OrcaSlicer in den Ordner „engine“ neben Lamina oder installiere es."));
        return;
    }
    m_dir = std::make_unique<QTemporaryDir>();
    const QString d = m_dir->path();
    bool ok = m_dir->isValid() && QDir(d).mkpath("out") && QDir(d).mkpath("data")
        && writeJson(d + "/machine.json", Recipe::machine(*job.printer));
    QStringList filaments;
    for (int i = 0; ok && i < job.slots_.size(); ++i) {
        filaments << d + QStringLiteral("/filament%1.json").arg(i);
        ok = writeJson(filaments.last(), Recipe::filament(*job.printer, job.slots_[i]));
    }
    QJsonArray objects, assembled; // Hoehenbereiche gelten erst nach dem Zusammenfuegen
    const int spools = int(job.slots_.size());
    const auto colour = [spools](quint8 c) { return c > spools ? quint8(0) : c; }; // Spule gibt es hier nicht
    // Bemalte Teile kennt nur das 3MF-Format. Alles andere laeuft weiter ueber STL, das repariert die Engine selbst.
    const bool painted = spools > 1 && std::any_of(job.objects.begin(), job.objects.end(), [&](const SliceObject &o) {
        return std::any_of(o.mesh->paint.cbegin(), o.mesh->paint.cend(), [&](quint8 c) { return colour(c) != 0; });
    });
    Plate3mf plate3mf;
    QString error;
    // Mit Wechselturm muessen alle Teile dieselben Schichten haben, Bereiche stoeren dann.
    QSet<int> colours;
    QSet<int> heights;
    for (const auto &o : job.objects) {
        QVector3D lo, hi;
        o.mesh->bounds(&lo, &hi, o.transform);
        heights << qRound((hi.z() - lo.z()) * 100);
        colours << o.slot;
        for (const auto &z : o.zones)
            if (z.slot >= 0)
                colours << z.slot;
        if (painted)
            for (const auto c : o.mesh->paint)
                if (colour(c))
                    colours << colour(c) - 1;
    }
    const bool blocked = colours.size() > 1 && heights.size() > 1;
    m_notes.clear();
    // Schraegen: entweder folgt die Duese schon beim Drucken der Form, oder es kommt am Ende eine glatte Haut darueber.
    const auto wish = Recipe::blend(*job.printer, job.recipe);
    const bool spiral = wish.value("spiral_mode") == "1";
    auto process = Recipe::process(*job.printer, job.recipe, job.slots_);
    m_world.clear();
    if (wish.value("lamina_slopes") == "2" && !spiral) {
        if (colours.size() > 1 || wish.value("fuzzy_skin", "none") != "none") {
            process["zaa_enabled"] = job.recipe.layer > .075 ? "1" : "0";
            m_notes << (colours.size() > 1 ? QStringLiteral("Glatt überziehen geht nur einfarbig, sonst verschmieren die Farben. Die Düse folgt stattdessen der Form.")
                                           : QStringLiteral("Raue Haut und glatt Überziehen schließen sich aus. Die Düse folgt stattdessen der Form."));
        } else {
            const auto n = [&](const char *key, double other) {
                const auto v = process.contains(QLatin1String(key)) ? process[QLatin1String(key)] : job.printer->machine[QLatin1String(key)];
                const auto s = v.isArray() ? v.toArray().first().toString() : v.toString();
                return s.isEmpty() ? other : s.toDouble();
            };
            m_glide = {};
            const double bore = n("nozzle_diameter", .4);
            m_glide.flat = .25 + bore / 2;
            m_glide.spacing = bore / 2;
            m_glide.layer = job.recipe.layer;
            m_glide.flow = job.slots_[*colours.begin()].tuned.value("skin", 1.).toDouble();
            m_glide.speed = wish.value("lamina_skin_speed", "30").toDouble();
            m_glide.band = qBound(1.2, n("nozzle_height", 2.5) * .6, 2.4);
            m_glide.liftSpeed = n("machine_max_speed_z", 12) * .7;
            m_glide.retract = n("retraction_length", .8);
            m_glide.accel = n("top_surface_acceleration", 1000);
            for (const auto &o : job.objects) {
                QVector3D lo, hi;
                o.mesh->bounds(&lo, &hi, o.transform);
                Mesh w{{}, o.mesh->v};
                for (auto &p : w.v)
                    p = o.transform.map(p) - QVector3D(0, 0, lo.z());
                m_world << w;
                if (job.tower.kind == "skin") // Testdruck: fuenf Felder nebeneinander
                    for (int k = 0; k < 5; ++k)
                        m_glide.fields.append({lo.x() + job.tower.band * (k + 1), job.tower.start + job.tower.step * k});
            }
            if (job.tower.kind == "skin")
                m_glide.flow = 1;
        }
    }
    ok = ok && writeJson(d + "/process.json", process);
    m_heat = {};
    m_think = wish.value("lamina_thermo", "1") == "1" && colours.size() == 1 && job.tower.kind.isEmpty();
    if (m_think) {
        const auto &slot = job.slots_[*colours.begin()];
        auto material = job.printer->material(slot.materialId);
        auto values = material["values"].toObject();
        for (auto it = slot.tuned.begin(); it != slot.tuned.end(); ++it)
            values[it.key()] = QJsonValue::fromVariant(it.value());
        material["values"] = values;
        const auto base = Recipe::filament(*job.printer, slot);
        const auto one = [](const QJsonValue &v) { return (v.isArray() ? v.toArray().first() : v).toString(); };
        m_thermo = {};
        m_thermo.stuff = Thermo::stuffOf(material, base);
        m_thermo.stuff.first = one(base["nozzle_temperature_initial_layer"]).toDouble();
        m_thermo.hottest = job.printer->info["maxNozzle"].toDouble(280);
        m_thermo.enclosed = job.printer->info["enclosed"].toBool();
        m_thermo.slowest = qMin(qMax(8., one(base["slow_down_min_speed"]).toDouble()), 20.);
    }
    // Wechselnde Schichthoehen kennt nur das 3MF-Format, und das braucht ein geschlossenes Netz.
    bool adaptive = wish.value("lamina_adaptive") == "1" && !spiral;
    if (adaptive && colours.size() > 1) {
        adaptive = false;
        m_notes << QStringLiteral("Feinere Schichten an Schrägen gehen nur einfarbig. Alle Schichten sind gleich hoch.");
    }
    if (adaptive && std::any_of(job.objects.begin(), job.objects.end(), [](const SliceObject &o) { return !o.zones.isEmpty(); })) {
        adaptive = false;
        m_notes << QStringLiteral("Feinere Schichten und eigene Werte nach Höhe schließen sich aus. Alle Schichten sind gleich hoch.");
    }
    if (adaptive && std::any_of(job.objects.begin(), job.objects.end(), [](const SliceObject &o) { return Analysis::of(*o.mesh, {}).openEdges > 0; })) {
        adaptive = false;
        m_notes << QStringLiteral("Ein Modell hat Löcher im Netz. Deshalb sind alle Schichten gleich hoch.");
    }
    const bool plate = painted || adaptive;
    for (int i = 0; ok && i < job.objects.size(); ++i) {
        const auto &o = job.objects[i];
        // Netz auf den Ursprung legen, die Lage kommt ueber pos_x/pos_y.
        QVector3D lo, hi;
        o.mesh->bounds(&lo, &hi, o.transform);
        QMatrix4x4 m;
        m.translate(-lo.x(), -lo.y(), -lo.z());
        const auto json = [](const QMap<QString, QString> &m) {
            QJsonObject j;
            for (auto it = m.begin(); it != m.end(); ++it)
                j[it.key()] = it.value();
            return j;
        };
        // Farbzonen werden herausgeschnitten und als ein Koerper aus mehreren Teilen uebergeben.
        // Ueber height_ranges ginge es auch, aber dann verweigert die Engine den Wechselturm.
        QVector<QPair<Mesh, int>> parts;
        QJsonArray ranges;
        Mesh rest = *o.mesh;
        for (auto &p : rest.v)
            p = (m * o.transform).map(p);
        auto zones = o.zones;
        std::sort(zones.begin(), zones.end(), [](const Zone &a, const Zone &b) { return a.from < b.from; });
        for (const auto &z : zones) {
            if (z.slot >= 0 && z.slot != o.slot) {
                if (z.from > .01) {
                    auto h = Shape::cut(rest, {}, float(z.from));
                    parts.append({h.lower, o.slot});
                    rest = h.upper;
                }
                if (z.to < hi.z() - lo.z() - .01) {
                    auto h = Shape::cut(rest, {}, float(z.to));
                    parts.append({h.lower, z.slot});
                    rest = h.upper;
                } else {
                    parts.append({rest, z.slot});
                    rest = {};
                }
            }
            if (z.params.isEmpty())
                continue;
            if (blocked) {
                const auto note = QStringLiteral("Eigene Füllung nach Höhe geht nicht, wenn verschieden hohe Teile mehrfarbig gedruckt werden. Sie wurde weggelassen.");
                if (!m_notes.contains(note))
                    m_notes << note;
                continue;
            }
            auto p = z.params;
            // Ohne Schichthoehe verwirft die Engine den Bereich.
            p["layer_height"] = QString::number(job.recipe.layer);
            ranges.append(QJsonObject{{"min_z", z.from}, {"max_z", z.to}, {"range_params", json(p)}});
        }
        parts.append({rest, o.slot});
        if (plate) {
            QVector<double> heights;
            if (adaptive)
                heights = Analysis::layerHeights(rest, process["initial_layer_print_height"].toString("0.2").toDouble(), job.recipe.layer, job.printer->info["layers"].toArray().first().toDouble(.08),
                                                 wish.value("lamina_slopes", "1") == "2" ? 25 : wish.value("lamina_slopes", "1") == "1" ? 12 : 4);
            for (auto &p : parts)
                for (auto &c : p.first.paint)
                    c = colour(c);
            plate3mf.add(parts, lo, o.slot, o.params, ranges, heights);
            continue;
        }
        for (int k = 0; ok && k < parts.size(); ++k) {
            if (parts[k].first.v.isEmpty())
                continue;
            const QString path = d + QStringLiteral("/teil%1-%2.stl").arg(i + 1).arg(k + 1);
            ok = parts[k].first.writeStl(path, {}, &error);
            QJsonObject part{{"path", QDir::toNativeSeparators(path)}, {"count", 1},
                             {"filaments", QJsonArray{parts[k].second + 1}},
                             {"pos_x", QJsonArray{lo.x()}}, {"pos_y", QJsonArray{lo.y()}},
                             {"pos_z", QJsonArray{0}}, {"assemble_index", QJsonArray{i + 1}}};
            if (!o.params.isEmpty())
                part["print_params"] = json(o.params);
            objects.append(part);
        }
        if (!ranges.isEmpty())
            assembled.append(QJsonObject{{"assemble_index", i + 1}, {"height_ranges", ranges}});
    }
    QStringList input{"--load-assemble-list", d + "/platte.json"};
    if (ok && plate) {
        // Gleichnamige Spulen haelt die Engine fuer dieselbe und laesst den Wechselturm weg.
        for (int i = 0; ok && i < spools; ++i) {
            auto f = Recipe::filament(*job.printer, job.slots_[i]);
            f["name"] = f["name"].toString() + QStringLiteral(" #%1").arg(i + 1);
            ok = writeJson(filaments[i], f);
        }
        ok = ok && plate3mf.save(d + "/platte.3mf", Recipe::machine(*job.printer), &error);
        input = {"--arrange", "0", d + "/platte.3mf"};
    }
    QJsonObject board{{"plate_name", "Lamina"}, {"need_arrange", false},
                      {"plate_params", QJsonObject{{"curr_bed_type", "High Temp Plate"}}}, {"objects", objects}};
    if (!assembled.isEmpty())
        board["assembled_params"] = assembled;
    ok = ok && (plate || writeJson(d + "/platte.json", {{"plates", QJsonArray{board}}}));
    if (!ok) {
        emit failed(QStringLiteral("Zwischendateien ließen sich nicht schreiben. Ist die Festplatte voll?"), error);
        return;
    }

    m_proc = std::make_unique<QProcess>();
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C.UTF-8");
    // Die Engine bringt eigene Bibliotheken mit, unsere wuerden sie stoeren.
    env.remove("LD_LIBRARY_PATH");
    m_proc->setProcessEnvironment(env);
    m_proc->setWorkingDirectory(d);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc.get(), &QProcess::finished, this, &Engine::done);
    connect(m_proc.get(), &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit failed(QStringLiteral("Die Slicing-Engine startet nicht."), m_proc->errorString());
    });
    m_proc->start(exe, QStringList{"--datadir", d + "/data", "--load-settings", d + "/machine.json;" + d + "/process.json",
                        "--load-filaments", filaments.join(';'), "--allow-mix-temp", "--slice", "0",
                        "--outputdir", d + "/out", "--debug", "1"} + input);
}

void Engine::cancel()
{
    m_cancelled = true;
    ++m_run;
    if (!m_proc)
        return;
    m_proc->disconnect(this);
    if (m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
        m_proc->waitForFinished(2000);
    }
    m_proc.release()->deleteLater();
}

static QString explain(const QString &e)
{
    const auto has = [&e](const char *s) { return e.contains(QLatin1String(s), Qt::CaseInsensitive); };
    if (has("outside") || has("exceed") || has("build volume") || has("out of"))
        return QStringLiteral("Ein Modell ragt über den Druckraum hinaus.");
    if (has("conflict") || has("collision") || has("too close"))
        return QStringLiteral("Modelle oder Reinigungsturm kommen sich zu nahe. „Anordnen“ schafft Platz.");
    if (has("empty") || has("no object") || has("no layers"))
        return QStringLiteral("Das Modell ist zu flach oder zu dünn zum Drucken.");
    return QStringLiteral("Das Slicen ist fehlgeschlagen.");
}

void Engine::done(int code, QProcess::ExitStatus status)
{
    if (m_cancelled)
        return;
    const QString out = m_dir->path() + "/out";
    const QString log = QString::fromUtf8(m_proc->readAll()).right(4000);
    // result.json schreibt die Engine nur unter Linux, unter Windows bleibt das Protokoll.
    QJsonObject result;
    QFile rf(out + "/result.json");
    if (rf.open(QIODevice::ReadOnly))
        result = QJsonDocument::fromJson(rf.readAll()).object();
    QFile gf(out + "/plate_1.gcode");
    if (status != QProcess::NormalExit || code != 0 || !gf.open(QIODevice::ReadOnly)) {
        const QString reason = result["error_string"].toString();
        emit failed(explain(reason + "\n" + log), (reason + "\n" + log).trimmed());
        return;
    }
    QStringList warnings = m_notes;
    for (const auto &p : result["sliced_plates"].toArray())
        if (const auto w = p.toObject()["warning_message"].toString(); !w.isEmpty())
            warnings << w;
    const auto finish = [this, run = m_run](const QByteArray &g, const QStringList &w) {
        if (run == m_run)
            emit finished(PostProcess::run(g, m_job.printer->id, m_job.tower, m_job.pngs, m_job.pngSizes), w);
    };
    if (m_world.isEmpty() && !m_think) {
        finish(gf.readAll(), warnings);
        return;
    }
    struct Out { QByteArray gcode; Glide::Report glide; Thermo::Report heat; };
    QtConcurrent::run([g = gf.readAll(), world = m_world, o = m_glide, think = m_think, thermo = m_thermo] {
        Out r{g, {}, {}};
        if (!world.isEmpty())
            r.gcode = Glide::run(r.gcode, world, o, &r.glide);
        if (think)
            r.gcode = Thermo::run(r.gcode, thermo, &r.heat);
        return r;
    }).then(this, [this, run = m_run, finish, warnings, skin = !m_world.isEmpty()](const Out &r) {
        if (run != m_run)
            return;
        m_heat = r.heat;
        auto w = warnings;
        if (r.heat.soft > qMax(10, int(r.heat.layers.size()) / 10))
            w << QStringLiteral("%1 Schichten bleiben beim Drucken sehr warm. Druck das Teil doppelt oder stell etwas daneben, dann hat jede Schicht mehr Zeit.").arg(r.heat.soft);
        if (skin && r.glide.strokes == 0)
            w << QStringLiteral("Zum Überziehen gab es keine passende Schräge. Das geht bis etwa 30 Grad.");
        else if (skin && r.glide.blocked > 100)
            w << QStringLiteral("An %1 cm² Schräge kommt die Düse nicht heran, ohne anzustoßen. Dort bleiben die Stufen.").arg(qRound(r.glide.blocked / 100));
        finish(r.gcode, w);
    });
}
