#include "Engine.h"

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
    QJsonArray objects;
    QString error;
    for (int i = 0; ok && i < job.objects.size(); ++i) {
        const auto &o = job.objects[i];
        // Netz auf den Ursprung legen, die Lage kommt ueber pos_x/pos_y.
        QVector3D lo, hi;
        o.mesh->bounds(&lo, &hi, o.transform);
        QMatrix4x4 m;
        m.translate(-lo.x(), -lo.y(), -lo.z());
        const QString path = d + QStringLiteral("/teil%1.stl").arg(i + 1);
        ok = o.mesh->writeStl(path, m * o.transform, &error);
        objects.append(QJsonObject{{"path", QDir::toNativeSeparators(path)}, {"count", 1},
                                   {"filaments", QJsonArray{o.slot + 1}},
                                   {"pos_x", QJsonArray{lo.x()}}, {"pos_y", QJsonArray{lo.y()}},
                                   {"pos_z", QJsonArray{0}}, {"assemble_index", QJsonArray{i + 1}}});
    }
    ok = ok && writeJson(d + "/platte.json", {{"plates", QJsonArray{QJsonObject{
        {"plate_name", "Lamina"}, {"need_arrange", false},
        {"plate_params", QJsonObject{{"curr_bed_type", "High Temp Plate"}}}, {"objects", objects}}}}});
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
    m_proc->start(exe, {"--datadir", d + "/data", "--load-settings", d + "/machine.json;" + d + "/process.json",
                        "--load-filaments", filaments.join(';'), "--load-assemble-list", d + "/platte.json",
                        "--allow-mix-temp", "--slice", "0", "--outputdir", d + "/out", "--debug", "1"});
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
    QStringList warnings;
    for (const auto &p : result["sliced_plates"].toArray())
        if (const auto w = p.toObject()["warning_message"].toString(); !w.isEmpty())
            warnings << w;
    emit finished(PostProcess::run(gf.readAll(), m_job.printer->id, m_job.tower, m_job.pngs, m_job.pngSizes), warnings);
}
