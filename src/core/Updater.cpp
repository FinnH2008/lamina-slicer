#include "Updater.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QVersionNumber>
#include <memory>

Updater::Updater(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder)
{
    m_net.setTransferTimeout(30000);
}

Updater::Release Updater::parse(const QByteArray &json, const QString &current)
{
    const auto o = QJsonDocument::fromJson(json).object();
    QString tag = o["tag_name"].toString();
    if (tag.startsWith('v'))
        tag.remove(0, 1);
    const auto next = QVersionNumber::fromString(tag);
    if (next.isNull() || o["draft"].toBool() || o["prerelease"].toBool()
        || next <= QVersionNumber::fromString(current))
        return {};
    for (const auto &x : o["assets"].toArray()) {
        const auto a = x.toObject();
        const QString digest = a["digest"].toString();
        const QUrl url(a["browser_download_url"].toString(), QUrl::StrictMode);
        const auto sha = QByteArray::fromHex(digest.mid(7).toLatin1());
        if (a["name"] == "Lamina-Setup.exe" && digest.startsWith("sha256:") && sha.size() == 32 && url.isValid())
            return {next.toString(), url, sha};
    }
    return {};
}

void Updater::check(const QUrl &api)
{
    if (m_busy || m_ready)
        return;
    m_busy = true;
    QNetworkRequest q(api);
    q.setRawHeader("Accept", "application/vnd.github+json");
    q.setHeader(QNetworkRequest::UserAgentHeader, "Lamina");
    auto *r = m_net.get(q);
    connect(r, &QNetworkReply::finished, this, [this, r] {
        r->deleteLater();
        m_release = r->error() == QNetworkReply::NoError ? parse(r->readAll(), QCoreApplication::applicationVersion()) : Release{};
        if (!m_release.version.isEmpty()) {
            download();
            return;
        }
        m_busy = false;
        emit idle(r->error() == QNetworkReply::NoError ? "current" : "unreachable");
    });
}

void Updater::download()
{
    QDir().mkpath(m_folder);
    if (intact()) { // vom letzten Mal schon geladen
        m_busy = false;
        m_ready = true;
        emit ready(m_release.version);
        return;
    }
    auto file = std::make_shared<QFile>(path());
    if (!file->open(QIODevice::WriteOnly)) {
        m_busy = false;
        emit idle("disk");
        return;
    }
    QNetworkRequest q(m_release.url);
    q.setHeader(QNetworkRequest::UserAgentHeader, "Lamina");
    auto *r = m_net.get(q);
    connect(r, &QNetworkReply::readyRead, this, [r, file] {
        if (file->write(r->readAll()) < 0)
            r->abort();
    });
    connect(r, &QNetworkReply::finished, this, [this, r, file] {
        r->deleteLater();
        if (r->error() == QNetworkReply::NoError)
            file->write(r->readAll());
        file->close();
        m_busy = false;
        m_ready = r->error() == QNetworkReply::NoError && intact();
        if (m_ready) {
            emit ready(m_release.version);
        } else {
            file->remove();
            emit idle("broken");
        }
    });
}

bool Updater::intact() const
{
    QFile f(path());
    QCryptographicHash h(QCryptographicHash::Sha256);
    return !m_release.sha256.isEmpty() && f.open(QIODevice::ReadOnly) && h.addData(&f) && h.result() == m_release.sha256;
}

bool Updater::install(bool restart)
{
    if (!m_ready || !intact())
        return false;
    return QProcess::startDetached(path(), {"/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART",
                                            restart ? "/restart=1" : "/restart=0"});
}
