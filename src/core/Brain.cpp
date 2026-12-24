#include "Brain.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTcpServer>
#include <QtConcurrent>
#include <private/qzipreader_p.h>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {
constexpr int IdleMs = 3 * 60 * 1000;
QString outside() { return qEnvironmentVariable("LAMINA_LLAMA"); } // eigenes llama-server, fuer Entwicklung und Linux
}

Brain::Brain(const QString &folder, const QJsonObject &manifest, QObject *parent) : QObject(parent), m_folder(folder)
{
    for (const char *k : {"runtime", "model", "eyes"}) {
        const auto o = manifest[QLatin1String(k)].toObject();
        if (QLatin1String(k) == QLatin1String("runtime") && !outside().isEmpty())
            continue;
        m_parts.append({o["file"].toString(), QUrl(o["url"].toString()), qint64(o["size"].toDouble()), QByteArray::fromHex(o["sha256"].toString().toLatin1())});
    }
    m_net.setTransferTimeout(30000);
    m_idle.setSingleShot(true);
    m_idle.setInterval(IdleMs);
    connect(&m_idle, &QTimer::timeout, this, &Brain::quit);
    m_knock.setInterval(400);
    connect(&m_knock, &QTimer::timeout, this, &Brain::knock);
    m_state = complete() ? Ready : Missing;
}

Brain::~Brain()
{
    pause();
    quit();
}

bool Brain::available()
{
#ifdef Q_OS_WIN
    return true;
#else
    return !outside().isEmpty();
#endif
}

double Brain::memoryGb()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    return GlobalMemoryStatusEx(&m) ? double(m.ullTotalPhys) / (1 << 30) : 0;
#else
    return double(sysconf(_SC_PHYS_PAGES)) * double(sysconf(_SC_PAGESIZE)) / (1 << 30);
#endif
}

QString Brain::program() const { return outside().isEmpty() ? m_folder + "/runtime/llama-server.exe" : outside(); }

bool Brain::complete() const
{
    // Fertige Dateien tragen ihren Namen erst nach bestandener Pruefung.
    for (const auto &p : m_parts)
        if (!QFile::exists(path(p)))
            return false;
    return QFile::exists(program());
}

qint64 Brain::bytes() const
{
    qint64 n = 0;
    for (const auto &p : m_parts)
        n += p.size;
    return n;
}

double Brain::progress() const
{
    if (m_state == Ready)
        return 1;
    qint64 n = 0;
    for (const auto &p : m_parts)
        n += QFile::exists(path(p)) ? p.size : qMin(p.size, QFileInfo(path(p) + ".part").size());
    return double(n) / qMax<qint64>(1, bytes());
}

void Brain::install()
{
    if (m_state != Missing)
        return;
    QDir().mkpath(m_folder);
    const qint64 need = qint64((1 - progress()) * bytes()) + 1'000'000'000;
    const QStorageInfo disk(m_folder);
    if (disk.isValid() && disk.bytesAvailable() < need) {
        emit installFailed(QStringLiteral("Auf der Festplatte fehlt Platz. Nötig sind rund %1 GB.").arg(qRound(need / 1e9)));
        return;
    }
    m_state = Loading;
    emit changed();
    if (!m_checking) // sonst macht die laufende Pruefung weiter
        next();
}

void Brain::next()
{
    for (const auto &p : m_parts)
        if (!QFile::exists(path(p))) {
            fetch(p);
            return;
        }
    if (!QFile::exists(program()) && !unpack(path(m_parts.first()))) {
        QFile::remove(path(m_parts.first()));
        fail(QStringLiteral("Das KI-Programm ließ sich nicht entpacken."));
        return;
    }
    // Reste aelterer Modelle wegraeumen.
    QStringList keep;
    for (const auto &p : m_parts)
        keep << p.file;
    for (const auto &f : QDir(m_folder).entryInfoList({"*.gguf", "*.part", "*.zip"}, QDir::Files))
        if (!keep.contains(f.fileName()))
            QFile::remove(f.filePath());
    m_state = Ready;
    emit changed();
    emit installed();
}

void Brain::fetch(const Part &p)
{
    m_file = std::make_unique<QFile>(path(p) + ".part");
    if (!m_file->open(QIODevice::Append)) {
        fail(QStringLiteral("Der KI-Ordner lässt sich nicht beschreiben."));
        return;
    }
    if (p.size > 0 && m_file->size() >= p.size) {
        check(p);
        return;
    }
    QNetworkRequest q(p.url);
    q.setHeader(QNetworkRequest::UserAgentHeader, "Lamina");
    q.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    q.setDecompressedSafetyCheckThreshold(-1);
    if (m_file->size() > 0)
        q.setRawHeader("Range", "bytes=" + QByteArray::number(m_file->size()) + "-");
    auto *r = m_reply = m_net.get(q);
    r->setReadBufferSize(4 << 20);
    const auto store = [this, r] {
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code == 200 && m_file->pos() > 0 && !r->property("begun").toBool()) // Server kann nicht fortsetzen
            m_file->resize(0);
        r->setProperty("begun", true);
        if ((code == 200 || code == 206) && m_file->write(r->readAll()) < 0)
            r->abort();
    };
    connect(r, &QNetworkReply::readyRead, this, [this, store] { store(); emit changed(); });
    connect(r, &QNetworkReply::finished, this, [this, r, p, store] {
        r->deleteLater();
        if (r != m_reply)
            return;
        m_reply = nullptr;
        if (r->error() != QNetworkReply::NoError) {
            store(); // was schon da ist, muss nicht noch einmal geladen werden
            const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code == 416) // liegengebliebener Rest passt nicht mehr
                m_file->remove();
            fail(code >= 400 ? QStringLiteral("Die KI ist gerade nicht zu bekommen (Fehler %1). Versuch es später noch einmal.").arg(code)
                             : QStringLiteral("Die Verbindung ist abgerissen. Geladenes bleibt erhalten."));
            return;
        }
        store();
        // Eine abgerissene Verbindung meldet Qt manchmal als fertig. Zu kurz heisst: spaeter fortsetzen, nicht loeschen.
        m_file->flush();
        if (m_file->size() < p.size) {
            fail(QStringLiteral("Die Verbindung ist abgerissen. Geladenes bleibt erhalten."));
            return;
        }
        check(p);
    });
}

void Brain::check(const Part &p)
{
    // Pruefsumme im Hintergrund, bei fast 3 GB dauert das ein paar Sekunden.
    m_file->close();
    const QString part = m_file->fileName();
    m_checking = true;
    QtConcurrent::run([part, sha = p.sha] {
        QFile f(part);
        QCryptographicHash h(QCryptographicHash::Sha256);
        return sha.size() == 32 && f.open(QIODevice::ReadOnly) && h.addData(&f) && h.result() == sha;
    }).then(this, [this, p, part](bool good) {
        m_checking = false;
        if (!good) {
            QFile::remove(part);
            fail(QStringLiteral("Eine Datei kam beschädigt an und wurde gelöscht. Starte den Download noch einmal."));
        } else if (!QFile::rename(part, path(p))) {
            fail(QStringLiteral("Der KI-Ordner lässt sich nicht beschreiben."));
        } else if (m_state == Loading) {
            next();
        }
    });
}

bool Brain::unpack(const QString &zip)
{
    QZipReader z(zip);
    const QString dir = m_folder + "/runtime";
    QDir(dir).removeRecursively();
    QDir().mkpath(dir);
    for (const auto &f : z.fileInfoList()) {
        const QString name = QFileInfo(f.filePath).fileName(); // nur der Name, nie ein Pfad aus dem Archiv
        if (!f.isFile || !(name == "llama-server.exe" || name.endsWith(".dll") || name.startsWith("LICENSE")))
            continue;
        QFile out(dir + "/" + name);
        const auto data = z.fileData(f.filePath);
        if (data.size() != f.size || !out.open(QIODevice::WriteOnly) || out.write(data) != data.size())
            return false;
    }
    return QFile::exists(program());
}

void Brain::fail(const QString &reason)
{
    if (m_state != Loading)
        return;
    m_state = Missing;
    m_file.reset();
    emit changed();
    emit installFailed(reason);
}

void Brain::pause()
{
    if (m_state != Loading)
        return;
    m_state = Missing;
    if (auto *r = m_reply) {
        m_reply = nullptr;
        r->abort();
    }
    if (!m_checking)
        m_file.reset();
    emit changed();
}

void Brain::remove()
{
    pause();
    quit();
    for (const auto &p : m_parts) {
        QFile::remove(path(p));
        QFile::remove(path(p) + ".part");
    }
    QDir(m_folder + "/runtime").removeRecursively();
    m_state = complete() ? Ready : Missing;
    emit changed();
}

// --- Fragen ---------------------------------------------------------------------
void Brain::ask(const QByteArray &body)
{
    if (m_state != Ready) {
        emit answered({});
        return;
    }
    m_body = body;
    m_idle.stop();
    if (m_up)
        send();
    else if (!m_proc)
        launch(m_gpu);
}

void Brain::launch(bool gpu)
{
    m_gpu = gpu;
    // Freien Anschluss suchen. Der Schluessel haelt andere Programme auf dem Rechner draussen.
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost);
    m_port = probe.serverPort();
    probe.close();
    QByteArray raw(24, 0);
    for (auto &c : raw)
        c = char(QRandomGenerator::system()->bounded(256));
    m_key = raw.toHex();

    m_proc = std::make_unique<QProcess>();
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LLAMA_API_KEY", m_key);
#ifdef Q_OS_WIN
    // Die Laufzeitbibliotheken von Microsoft liegen neben Lamina.
    env.insert("PATH", QDir::toNativeSeparators(QCoreApplication::applicationDirPath()) + ";" + env.value("PATH"));
    m_proc->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a) { a->flags |= CREATE_NO_WINDOW; });
#else
    env.remove("LD_LIBRARY_PATH");
#endif
    m_proc->setProcessEnvironment(env);
    m_proc->setStandardOutputFile(QProcess::nullDevice());
    m_proc->setStandardErrorFile(m_folder + "/protokoll.txt");
    const auto over = [this, run = ++m_run] {
        if (run != m_run)
            return;
        // Manche Grafiktreiber steigen aus. Dann rechnet der Prozessor.
        const bool again = m_gpu;
        m_up = false;
        m_knock.stop();
        QTimer::singleShot(0, this, [this, run, again] {
            if (run != m_run)
                return;
            m_proc.reset();
            if (again && !m_body.isEmpty())
                launch(false);
            else
                finish({});
        });
    };
    connect(m_proc.get(), &QProcess::finished, this, over);
    connect(m_proc.get(), &QProcess::errorOccurred, this, [over](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) over(); });
    QStringList args{"-m", path(m_parts[m_parts.size() - 2]), "--mmproj", path(m_parts.last()), "--host", "127.0.0.1",
                     "--port", QString::number(m_port), "-c", "4096", "-np", "1", "--cache-ram", "0",
                     "--reasoning", "off", "--offline", "--no-ui", "--sleep-idle-seconds", "240"};
    if (!gpu)
        args << "--device" << "none" << "--no-mmproj-offload";
    m_knocks = 0;
    m_proc->start(program(), args);
    m_knock.start();
}

void Brain::knock()
{
    if (++m_knocks > 450) { // drei Minuten fuer langsame Festplatten
        quit();
        finish({});
        return;
    }
    auto *r = m_net.get(QNetworkRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/health").arg(m_port))));
    connect(r, &QNetworkReply::finished, this, [this, r, run = m_run] {
        r->deleteLater();
        if (run != m_run || m_up || r->error() != QNetworkReply::NoError)
            return;
        m_up = true;
        m_knock.stop();
        send();
    });
}

void Brain::send()
{
    if (m_body.isEmpty())
        return;
    QNetworkRequest q(QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions").arg(m_port)));
    q.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    q.setRawHeader("Authorization", "Bearer " + m_key);
    q.setTransferTimeout(240000);
    auto *r = m_net.post(q, m_body);
    connect(r, &QNetworkReply::finished, this, [this, r, run = m_run] {
        r->deleteLater();
        if (run != m_run || (r->error() != QNetworkReply::NoError && m_proc && m_proc->state() == QProcess::NotRunning))
            return; // abgestuerzt, der zweite Anlauf laeuft schon
        if (r->error() == QNetworkReply::RemoteHostClosedError || r->error() == QNetworkReply::ConnectionRefusedError)
            return;
        finish(r->error() == QNetworkReply::NoError ? r->readAll() : QByteArray());
    });
}

void Brain::finish(const QByteArray &reply)
{
    if (m_body.isEmpty())
        return;
    m_body.clear();
    if (m_proc)
        m_idle.start();
    emit answered(reply);
}

void Brain::quit()
{
    ++m_run;
    m_body.clear();
    m_up = false;
    m_knock.stop();
    m_idle.stop();
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->waitForFinished(2000);
        m_proc.reset();
    }
}
