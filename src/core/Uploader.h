#pragma once
#include <QNetworkAccessManager>
#include <QObject>

// Schickt G-Code per Moonraker (Kobra S1 mit Rinkhals) oder PrusaLink (MINI+).
class Uploader : public QObject
{
    Q_OBJECT
public:
    explicit Uploader(QObject *parent = nullptr);
    void test(const QString &kind, const QString &host, const QString &secret);
    void send(const QString &kind, const QString &host, const QString &secret, const QString &fileName,
              const QByteArray &gcode, bool print);
    static QUrl baseUrl(const QString &kind, const QString &host);

signals:
    void progress(double value);
    void done(bool ok, const QString &message);

private:
    void watch(QNetworkReply *reply, const QString &okText);
    QNetworkAccessManager m_net;
    QString m_secret;
};
