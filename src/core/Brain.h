#pragma once
#include <QCryptographicHash>
#include <QFile>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <memory>

class QNetworkReply;

// Die KI auf dem eigenen Rechner: holen, pruefen, starten, fragen, wieder beenden.
class Brain : public QObject
{
    Q_OBJECT
public:
    enum State { Missing, Loading, Ready };

    Brain(const QString &folder, const QJsonObject &manifest, QObject *parent = nullptr);
    ~Brain() override;

    State state() const { return m_state; }
    double progress() const;       // 0 bis 1 ueber alle Dateien
    qint64 bytes() const;          // Groesse des Downloads
    static double memoryGb();      // Arbeitsspeicher des Rechners
    static bool available();       // gibt es hier ein Programm, das das Modell ausfuehrt?

    void install();
    void pause();                  // Geladenes bleibt liegen und wird fortgesetzt
    void remove();
    void ask(const QByteArray &body);
    void quit();                   // laufende Frage abbrechen, Speicher freigeben

signals:
    void changed();
    void installed();
    void installFailed(const QString &reason);
    void answered(const QByteArray &reply); // leer = hat nicht geklappt

private:
    struct Part { QString file; QUrl url; qint64 size; QByteArray sha; };
    QString path(const Part &p) const { return m_folder + "/" + p.file; }
    QString program() const;
    bool complete() const;
    void next();
    void fetch(const Part &p);
    void check(const Part &p);
    bool unpack(const QString &zip);
    void fail(const QString &reason);
    void launch(bool gpu);
    void knock();
    void send();
    void finish(const QByteArray &reply);

    QString m_folder;
    QVector<Part> m_parts;
    QNetworkAccessManager m_net;
    QNetworkReply *m_reply = nullptr;
    std::unique_ptr<QFile> m_file;
    std::unique_ptr<QProcess> m_proc;
    QTimer m_idle, m_knock;
    QByteArray m_body, m_key;
    State m_state = Missing;
    quint16 m_port = 0;
    int m_run = 0, m_knocks = 0;
    bool m_up = false, m_gpu = true, m_checking = false;
};
