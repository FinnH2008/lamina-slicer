#pragma once
#include <QCryptographicHash>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

// Holt neue Versionen aus den GitHub-Releases. Installiert wird erst beim Beenden.
class Updater : public QObject
{
    Q_OBJECT
public:
    struct Release { QString version; QUrl url; QByteArray sha256; };

    explicit Updater(const QString &folder, QObject *parent = nullptr);
    void check(const QUrl &api = QUrl("https://api.github.com/repos/FinnH2008/lamina-slicer/releases/latest"));

    QString readyVersion() const { return m_ready ? m_release.version : QString(); }
    // Prueft die Datei ein zweites Mal und startet den Installer.
    bool install(bool restart);

    // Leere Version, wenn nichts Neueres oder nichts Pruefbares dabei ist.
    static Release parse(const QByteArray &json, const QString &current);

signals:
    void ready(const QString &version);
    void idle(const QString &reason); // aktuell oder gerade nicht erreichbar

private:
    void download();
    bool intact() const;
    QString path() const { return m_folder + "/Lamina-Setup.exe"; }

    QNetworkAccessManager m_net;
    QString m_folder;
    Release m_release;
    bool m_ready = false, m_busy = false;
};
