#include "Monitor.h"
#include "Uploader.h"

#include <QAuthenticator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

Monitor::Monitor(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(3000);
    m_net.setTransferTimeout(5000);
    connect(&m_timer, &QTimer::timeout, this, &Monitor::poll);
    connect(&m_net, &QNetworkAccessManager::authenticationRequired, this, [this](QNetworkReply *r, QAuthenticator *a) {
        if (r->property("tried").toBool())
            return;
        r->setProperty("tried", true);
        a->setUser("maker");
        a->setPassword(m_secret);
    });
}

void Monitor::start(const QString &kind, const QString &host, const QString &secret)
{
    stop();
    m_kind = kind;
    m_host = host;
    m_secret = secret;
    m_misses = 0;
    if (Uploader::baseUrl(kind, host).isEmpty()) {
        emit lost(QStringLiteral("Diese Adresse ist ungültig. Beispiel: 192.168.1.40"));
        return;
    }
    m_timer.start();
    poll();
}

void Monitor::stop()
{
    ++m_run;
    m_timer.stop();
    m_waiting = false;
    m_job.clear();
}

void Monitor::poll()
{
    if (m_waiting)
        return;
    m_waiting = true;
    QUrl u = Uploader::baseUrl(m_kind, m_host);
    if (m_kind == "moonraker") {
        u.setPath("/printer/objects/query");
        u.setQuery("print_stats&extruder&heater_bed&virtual_sdcard");
    } else {
        u.setPath("/api/v1/status");
    }
    auto *r = m_net.get(QNetworkRequest(u));
    connect(r, &QNetworkReply::finished, this, [this, r, run = m_run] {
        r->deleteLater();
        if (run != m_run)
            return;
        m_waiting = false;
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto s = r->error() == QNetworkReply::NoError ? parse(m_kind, r->readAll()) : QVariantMap{};
        if (!s.isEmpty()) {
            m_misses = 0;
            m_job = s["job"].toString();
            emit updated(s);
        } else if (code == 401 || code == 403 || ++m_misses >= 3) {
            stop();
            emit lost(code == 401 || code == 403 ? QStringLiteral("Der Drucker lehnt das Passwort ab.")
                                                 : QStringLiteral("Unter dieser Adresse antwortet kein Drucker."));
        }
    });
}

void Monitor::command(const QString &what)
{
    QUrl u = Uploader::baseUrl(m_kind, m_host);
    if (!active() || u.isEmpty())
        return;
    QNetworkReply *r = nullptr;
    if (m_kind == "moonraker") {
        u.setPath("/printer/print/" + (what == "stop" ? QStringLiteral("cancel") : what));
        QNetworkRequest q(u);
        q.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        r = m_net.post(q, QByteArray("{}"));
    } else if (!m_job.isEmpty()) {
        u.setPath("/api/v1/job/" + m_job + (what == "stop" ? QString() : "/" + what));
        r = what == "stop" ? m_net.deleteResource(QNetworkRequest(u)) : m_net.put(QNetworkRequest(u), QByteArray());
    }
    if (r)
        connect(r, &QNetworkReply::finished, this, [this, r] { r->deleteLater(); poll(); });
}

QVariantMap Monitor::parse(const QString &kind, const QByteArray &json)
{
    const auto o = QJsonDocument::fromJson(json).object();
    if (kind == "moonraker") {
        const auto s = o["result"].toObject()["status"].toObject();
        const auto p = s["print_stats"].toObject(), e = s["extruder"].toObject(), b = s["heater_bed"].toObject();
        if (p.isEmpty())
            return {};
        static const QHash<QString, QString> map{{"standby", "idle"}, {"printing", "printing"}, {"paused", "paused"},
                                                 {"complete", "done"}, {"cancelled", "idle"}, {"error", "error"}};
        const double f = qBound(0., s["virtual_sdcard"].toObject()["progress"].toDouble(), 1.);
        const double spent = p["print_duration"].toDouble();
        return {{"state", map.value(p["state"].toString(), "busy")}, {"progress", f}, {"file", p["filename"].toString()},
                {"remaining", f > .02 ? spent / f - spent : -1.}, {"nozzle", e["temperature"].toDouble()},
                {"nozzleTarget", e["target"].toDouble()}, {"bed", b["temperature"].toDouble()}, {"bedTarget", b["target"].toDouble()}};
    }
    const auto p = o["printer"].toObject(), j = o["job"].toObject();
    if (p.isEmpty())
        return {};
    static const QHash<QString, QString> map{{"IDLE", "idle"}, {"READY", "idle"}, {"PRINTING", "printing"}, {"PAUSED", "paused"},
                                             {"FINISHED", "done"}, {"STOPPED", "idle"}, {"ERROR", "error"}, {"ATTENTION", "error"}};
    return {{"state", map.value(p["state"].toString(), "busy")}, {"progress", qBound(0., j["progress"].toDouble() / 100, 1.)},
            {"file", QString()}, {"remaining", j.contains("time_remaining") ? j["time_remaining"].toDouble() : -1.},
            {"job", j.contains("id") ? QString::number(j["id"].toInteger()) : QString()},
            {"nozzle", p["temp_nozzle"].toDouble()}, {"nozzleTarget", p["target_nozzle"].toDouble()},
            {"bed", p["temp_bed"].toDouble()}, {"bedTarget", p["target_bed"].toDouble()}};
}
