#pragma once
#include "Scene.h"
#include "core/Engine.h"
#include "core/Updater.h"
#include "core/Uploader.h"
#include <QFutureWatcher>
#include <QQmlEngine>
#include <QSettings>
#include <QTimer>

// Bindeglied zwischen Kern und Oberflaeche.
class App : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(Scene *scene READ scene CONSTANT)
    Q_PROPERTY(QVariantList printers READ printers CONSTANT)
    Q_PROPERTY(QVariantMap printer READ printer NOTIFY printerChanged)
    Q_PROPERTY(QVariantList materials READ materials NOTIFY printerChanged)
    Q_PROPERTY(QVariantList recipes READ recipes NOTIFY printerChanged)
    Q_PROPERTY(QVariantList slotList READ slotList NOTIFY slotsChanged)
    Q_PROPERTY(QString recipeId READ recipeId NOTIFY recipeChanged)
    Q_PROPERTY(QVariantMap recipe READ recipe NOTIFY recipeChanged)
    Q_PROPERTY(QVariantList settingList READ settingList NOTIFY recipeChanged)
    Q_PROPERTY(bool engineReady READ engineReady CONSTANT)
    Q_PROPERTY(bool slicing READ slicing NOTIFY sliceChanged)
    Q_PROPERTY(bool sliced READ sliced NOTIFY sliceChanged)
    Q_PROPERTY(bool trial READ trial NOTIFY sliceChanged) // zuletzt lief ein Kalibrierdruck
    Q_PROPERTY(bool stale READ stale NOTIFY sliceChanged)
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY sliceChanged)
    Q_PROPERTY(ToolpathGeometry *toolpath READ toolpath NOTIFY sliceChanged)
    Q_PROPERTY(bool expert READ expert WRITE setExpert NOTIFY prefsChanged)
    Q_PROPERTY(bool calm READ calm WRITE setCalm NOTIFY prefsChanged)
    Q_PROPERTY(bool canUpdate READ canUpdate CONSTANT) // nur die installierte Windows-Version
    Q_PROPERTY(bool autoUpdate READ autoUpdate WRITE setAutoUpdate NOTIFY prefsChanged)
    Q_PROPERTY(QString updateReady READ updateReady NOTIFY updateChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QStringList recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(bool sending READ sending NOTIFY sendingChanged)
    Q_PROPERTY(double sendProgress READ sendProgress NOTIFY sendingChanged)
public:
    explicit App(QObject *parent = nullptr);

    Scene *scene() { return &m_scene; }
    QVariantList printers() const;
    QVariantMap printer() const;
    QVariantList materials() const;
    QVariantList recipes() const;
    QVariantList slotList() const;
    QString recipeId() const { return m_recipeId; }
    QVariantMap recipe() const;
    QVariantList settingList() const;
    bool engineReady() const { return !Engine::find().isEmpty(); }
    bool slicing() const { return m_slicing; }
    bool sliced() const { return !m_gcode.isEmpty(); }
    bool trial() const { return m_trial; }
    bool stale() const { return m_stale; }
    QVariantMap stats() const { return m_stats; }
    ToolpathGeometry *toolpath() { return &m_toolpath; }
    bool expert() const { return m_expert; }
    void setExpert(bool on);
    bool calm() const { return m_calm; }
    void setCalm(bool on);
    bool canUpdate() const;
    bool autoUpdate() const { return m_autoUpdate; }
    void setAutoUpdate(bool on);
    QString updateReady() const { return m_updater.readyVersion(); }
    QString version() const { return LAMINA_VERSION; }
    // Beim Beenden aufrufen: installiert, falls geladen und erlaubt.
    void installUpdate();
    QStringList recent() const { return m_recent; }
    bool sending() const { return m_sending; }
    double sendProgress() const { return m_progress; }

    Q_INVOKABLE void open(const QList<QUrl> &urls);
    Q_INVOKABLE void openSample();
    Q_INVOKABLE void restartForUpdate();
    Q_INVOKABLE void setPrinter(const QString &id);
    Q_INVOKABLE void setSlotMaterial(int slot, const QString &materialId);
    Q_INVOKABLE void setSlotColor(int slot, const QColor &color);
    Q_INVOKABLE void addSlot();
    Q_INVOKABLE void removeSlot(int slot);
    Q_INVOKABLE void setRecipe(const QString &id);
    Q_INVOKABLE void setMix(double speed, double beauty, double strength);
    Q_INVOKABLE void setLayer(double mm);
    Q_INVOKABLE void setSupports(bool on);
    Q_INVOKABLE void setBrim(bool on);
    Q_INVOKABLE void setFlushMultiplier(double v);
    Q_INVOKABLE bool setManual(const QString &key, const QString &value);
    Q_INVOKABLE void clearManual(const QString &key);
    Q_INVOKABLE void slice();
    Q_INVOKABLE void cancelSlice();
    Q_INVOKABLE bool exportTo(const QUrl &url);
    Q_INVOKABLE QString suggestedName() const;
    Q_INVOKABLE void testPrinter(const QString &host, const QString &secret);
    Q_INVOKABLE void sendToPrinter(const QString &host, const QString &secret, bool print);
    Q_INVOKABLE QString savedHost() const;
    // Kalibrieren
    Q_INVOKABLE QVariantMap calibration(const QString &kind) const;
    Q_INVOKABLE void sliceCalibration(const QString &kind);
    Q_INVOKABLE void saveTuning(const QString &key, double value);
    Q_INVOKABLE void clearTuning();
    // Vorschau
    Q_INVOKABLE double progressAtLayer(int layer) const;
    Q_INVOKABLE int layerAt(double progress) const;
    Q_INVOKABLE QVector3D nozzleAt(double progress) const;

    SliceJob job() const;
    const GCodeDoc &doc() const { return m_doc; }
    const QByteArray &gcode() const { return m_gcode; }

signals:
    void printerChanged();
    void slotsChanged();
    void recipeChanged();
    void sliceChanged();
    void prefsChanged();
    void updateChanged();
    void recentChanged();
    void sendingChanged();
    void toast(const QString &text, bool good);
    void sliceDone();
    void sliceFailed(const QString &message, const QString &details);
    void sent(bool started);

private:
    const Library::Printer &lib() const { return *m_library.printer(m_printerId); }
    QVariantMap describe(const QJsonObject &material) const;
    Slot makeSlot(const QString &materialId, const QColor &color) const;
    void invalidate();
    void run(SliceJob job, const QString &title);
    void updateBed();
    void saveSlots();
    void loadSlots();

    QSettings m_settings;
    Library m_library;
    Scene m_scene;
    Engine m_engine;
    Uploader m_uploader;
    Updater m_updater;
    QTimer m_updateTimer;
    bool m_autoUpdate = true, m_restart = false;
    QString m_printerId, m_recipeId, m_title;
    RecipeState m_recipe;
    QVector<Slot> m_slots;
    QStringList m_recent;
    bool m_expert = false, m_calm = false, m_slicing = false, m_stale = true, m_trial = false, m_sending = false, m_print = false, m_testing = false;
    double m_progress = 0;
    int m_generation = 0;
    QByteArray m_gcode;
    GCodeDoc m_doc;
    ToolpathGeometry m_toolpath;
    QVariantMap m_stats;
};
