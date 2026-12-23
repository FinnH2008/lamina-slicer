#include "Uploader.h"

#include <QAuthenticator>
#include <QHttpMultiPart>
#include <QNetworkReply>

Uploader::Uploader(QObject *parent) : QObject(parent)
{
    m_net.setTransferTimeout(30000);
    // PrusaLink: Benutzer "maker" mit dem Passwort aus dem Druckermenue.
    connect(&m_net, &QNetworkAccessManager::authenticationRequired, this,
            [this](QNetworkReply *r, QAuthenticator *a) {
                if (r->property("tried").toBool())
                    return;
                r->setProperty("tried", true);
                a->setUser("maker");
                a->setPassword(m_secret);
            });
}

QUrl Uploader::baseUrl(const QString &kind, const QString &host)
{
    QString h = host.trimmed();
    if (h.isEmpty())
        return {};
    if (!h.contains("://"))
        h.prepend("http://");
    QUrl u(h, QUrl::StrictMode);
    if (!u.isValid() || u.host().isEmpty() || (u.scheme() != "http" && u.scheme() != "https"))
        return {};
    if (kind == "moonraker" && u.port() < 0 && u.scheme() == "http")
        u.setPort(7125);
    u.setPath({});
    u.setQuery(QString());
    return u;
}

static QUrl at(QUrl u, const QString &path)
{
    u.setPath(path);
    return u;
}

void Uploader::watch(QNetworkReply *r, const QString &okText)
{
    connect(r, &QNetworkReply::uploadProgress, this, [this](qint64 a, qint64 b) {
        if (b > 0)
            emit progress(double(a) / double(b));
    });
    connect(r, &QNetworkReply::finished, this, [this, r, okText] {
        r->deleteLater();
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() == QNetworkReply::NoError)
            emit done(true, okText);
        else if (code == 401 || code == 403)
            emit done(false, QStringLiteral("Der Drucker lehnt das Passwort ab."));
        else if (code == 409)
            emit done(false, QStringLiteral("Der Drucker ist beschäftigt oder die Datei gibt es schon."));
        else if (code)
            emit done(false, QStringLiteral("Der Drucker antwortet mit Fehler %1.").arg(code));
        else
            emit done(false, QStringLiteral("Unter dieser Adresse antwortet kein Drucker."));
    });
}

void Uploader::test(const QString &kind, const QString &host, const QString &secret)
{
    const auto u = baseUrl(kind, host);
    if (u.isEmpty()) {
        emit done(false, QStringLiteral("Diese Adresse ist ungültig. Beispiel: 192.168.1.40"));
        return;
    }
    m_secret = secret;
    QNetworkRequest q(at(u, kind == "moonraker" ? "/server/info" : "/api/v1/status"));
    q.setTransferTimeout(6000);
    watch(m_net.get(q), QStringLiteral("Verbunden."));
}

void Uploader::send(const QString &kind, const QString &host, const QString &secret, const QString &fileName,
                    const QByteArray &gcode, bool print)
{
    const auto u = baseUrl(kind, host);
    if (u.isEmpty()) {
        emit done(false, QStringLiteral("Diese Adresse ist ungültig. Beispiel: 192.168.1.40"));
        return;
    }
    m_secret = secret;
    const QString ok = print ? QStringLiteral("Der Druck startet.") : QStringLiteral("Datei liegt auf dem Drucker.");
    if (kind == "moonraker") {
        auto *mp = new QHttpMultiPart(QHttpMultiPart::FormDataType);
        const auto field = [mp](const QByteArray &name, const QByteArray &value) {
            QHttpPart p;
            p.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"" + name + "\"");
            p.setBody(value);
            mp->append(p);
        };
        field("root", "gcodes");
        field("print", print ? "true" : "false");
        QHttpPart file;
        file.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        file.setHeader(QNetworkRequest::ContentDispositionHeader,
                       "form-data; name=\"file\"; filename=\"" + fileName.toUtf8() + "\"");
        file.setBody(gcode);
        mp->append(file);
        auto *r = m_net.post(QNetworkRequest(at(u, "/server/files/upload")), mp);
        mp->setParent(r);
        watch(r, ok);
    } else {
        QNetworkRequest q(at(u, "/api/v1/files/usb/" + fileName));
        q.setHeader(QNetworkRequest::ContentTypeHeader, "text/x.gcode");
        q.setRawHeader("Overwrite", "?1");
        q.setRawHeader("Print-After-Upload", print ? "?1" : "?0");
        watch(m_net.put(q, gcode), ok);
    }
}
