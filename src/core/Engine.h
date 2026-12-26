#pragma once
#include "GCode.h"
#include "Glide.h"
#include "Thermo.h"
#include "Mesh.h"
#include "Recipe.h"
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <memory>

// Hoehenbereich mit eigenen Werten, auch mit eigener Farbe.
struct Zone {
    double from = 0, to = 0;
    int slot = -1;                 // -1 = wie das Modell
    QMap<QString, QString> params;
};

struct SliceObject {
    const Mesh *mesh;
    QMatrix4x4 transform; // Modell -> Druckbett, z = 0 ist die Platte
    int slot = 0;
    QMap<QString, QString> params;
    QVector<Zone> zones;
};

struct SliceJob {
    const Library::Printer *printer;
    RecipeState recipe;
    QVector<Slot> slots_;
    QVector<SliceObject> objects;
    PostProcess::Tower tower;
    QVector<QByteArray> pngs;
    QVector<QSize> pngSizes;
};

// Steuert OrcaSlicer als eigenen Prozess ohne Fenster.
class Engine : public QObject
{
    Q_OBJECT
public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

    static QString find(); // leer, wenn keine Engine da ist
    void start(const SliceJob &job);
    void cancel();
    bool running() const { return m_proc && m_proc->state() != QProcess::NotRunning; }

    // Ergebnis des Rechenkerns zum letzten Lauf, leer, wenn er aus war.
    const Thermo::Report &heat() const { return m_heat; }

signals:
    void finished(const QByteArray &gcode, const QStringList &warnings);
    void failed(const QString &message, const QString &details);

private:
    void done(int code, QProcess::ExitStatus status);

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QProcess> m_proc;
    SliceJob m_job;
    QVector<Mesh> m_world;    // Teile an ihrem Platz, fuer das Ueberziehen der Schraegen
    Glide::Options m_glide;
    bool m_think = false;    // Rechenkern fuer Temperatur und Luft
    Thermo::Options m_thermo;
    Thermo::Report m_heat;
    int m_run = 0;            // zaehlt mit, damit Abgebrochenes nicht spaeter ankommt
    QStringList m_notes; // was wir selbst weglassen mussten
    bool m_cancelled = false;
};
