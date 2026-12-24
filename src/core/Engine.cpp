#include "Engine.h"
#include "Plate3mf.h"
#include "Shape.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimer>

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
        && writeJson(d + "/machine.json", Recipe::machine(*job.printer))
        && writeJson(d + "/process.json", Recipe::process(*job.printer, job.recipe, job.slots_));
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
                m_notes = {QStringLiteral("Eigene Füllung nach Höhe geht nicht, wenn verschieden hohe Teile mehrfarbig gedruckt werden. Sie wurde weggelassen.")};
                continue;
            }
            auto p = z.params;
            // Ohne Schichthoehe verwirft die Engine den Bereich.
            p["layer_height"] = QString::number(job.recipe.layer);
            ranges.append(QJsonObject{{"min_z", z.from}, {"max_z", z.to}, {"range_params", json(p)}});
        }
        parts.append({rest, o.slot});
        if (painted) {
            for (auto &p : parts)
                for (auto &c : p.first.paint)
                    c = colour(c);
            plate3mf.add(parts, lo, o.slot, o.params, ranges);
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
    if (ok && painted) {
        // Gleichnamige Spulen haelt die Engine fuer dieselbe und laesst den Wechselturm weg.
        for (int i = 0; ok && i < spools; ++i) {
            auto f = Recipe::filament(*job.printer, job.slots_[i]);
            f["name"] = f["name"].toString() + QStringLiteral(" #%1").arg(i + 1);
            ok = writeJson(filaments[i], f);
        }
        ok = ok && plate3mf.save(d + "/platte.3mf", Recipe::machine(*job.printer), &error);
        input = {"--arrange", "0", d + "/platte.3mf"};
    }
    QJsonObject plate{{"plate_name", "Lamina"}, {"need_arrange", false},
                      {"plate_params", QJsonObject{{"curr_bed_type", "High Temp Plate"}}}, {"objects", objects}};
    if (!assembled.isEmpty())
        plate["assembled_params"] = assembled;
    ok = ok && (painted || writeJson(d + "/platte.json", {{"plates", QJsonArray{plate}}}));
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
    emit finished(PostProcess::run(gf.readAll(), m_job.printer->id, m_job.tower, m_job.pngs, m_job.pngSizes), warnings);
}
