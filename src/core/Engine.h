#pragma once
#include "GCode.h"
#include "Mesh.h"
#include "Recipe.h"
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <memory>

struct SliceObject {
    const Mesh *mesh;
    QMatrix4x4 transform; // Modell -> Druckbett, z = 0 ist die Platte
    int slot = 0;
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

signals:
    void finished(const QByteArray &gcode, const QStringList &warnings);
    void failed(const QString &message, const QString &details);

private:
    void done(int code, QProcess::ExitStatus status);

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QProcess> m_proc;
    SliceJob m_job;
    bool m_cancelled = false;
};
