#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// Liest den Druckerstand und kann anhalten, fortsetzen und abbrechen.
class Monitor : public QObject
{
    Q_OBJECT
public:
    explicit Monitor(QObject *parent = nullptr);
    void start(const QString &kind, const QString &host, const QString &secret);
    void stop();
    bool active() const { return m_timer.isActive(); }
    void command(const QString &what); // pause, resume, stop

    // state: idle, printing, paused, done, error, busy
    static QVariantMap parse(const QString &kind, const QByteArray &json);

signals:
    void updated(const QVariantMap &status);
    void lost(const QString &reason);

private:
    void poll();
    QNetworkAccessManager m_net;
    QTimer m_timer;
    QString m_kind, m_host, m_secret, m_job;
    int m_misses = 0, m_run = 0;
    bool m_waiting = false;
};
