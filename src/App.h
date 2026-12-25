#pragma once
#include "Guide.h"
#include "Scene.h"
#include "core/Rig.h"
#include "core/Engine.h"
#include "core/Monitor.h"
#include "core/Updater.h"
#include "core/Uploader.h"
#include <QFutureWatcher>
#include <QQmlEngine>
#include <QSettings>
#include <QTimer>
#include <memory>
#include <vector>

// Bindeglied zwischen Kern und Oberflaeche.
class App : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(Scene *scene READ scene CONSTANT)
    Q_PROPERTY(Guide *guide READ guide CONSTANT)
    Q_PROPERTY(bool welcomed READ welcomed WRITE setWelcomed NOTIFY prefsChanged)
    Q_PROPERTY(QVariantList printers READ printers CONSTANT)
    Q_PROPERTY(QVariantMap printer READ printer NOTIFY printerChanged)
    Q_PROPERTY(QVariantMap hardware READ hardware NOTIFY printerChanged) // Duese und Platte samt Auswahl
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
    Q_PROPERTY(bool newsWaiting READ newsWaiting CONSTANT) // seit dem letzten Start kam ein Update
    Q_PROPERTY(QStringList recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(QVariantList pauses READ pauses NOTIFY pausesChanged)
    Q_PROPERTY(QVariantList race READ race NOTIFY raceChanged)
    Q_PROPERTY(QVariantList spools READ spools NOTIFY spoolsChanged)
    Q_PROPERTY(QVariantList logbook READ logbook NOTIFY logbookChanged)
    Q_PROPERTY(QVariantMap live READ live NOTIFY liveChanged)
    Q_PROPERTY(bool sending READ sending NOTIFY sendingChanged)
    Q_PROPERTY(double sendProgress READ sendProgress NOTIFY sendingChanged)
public:
    explicit App(QObject *parent = nullptr);

    Scene *scene() { return &m_scene; }
    Guide *guide() { return &m_guide; }
    bool welcomed() const { return m_welcomed; } // Einrichtung schon gesehen
    void setWelcomed(bool on);
    QVariantMap hardware() const;
    Q_INVOKABLE void setHardware(double nozzle, const QString &tip, const QString &plate);
    bool newsWaiting() const { return m_newsWaiting; }
    Q_INVOKABLE void newsSeen();
    const Library::Printer &library() const { return lib(); }
    const QVector<Slot> &loaded() const { return m_slots; }
    // Fuer den Berater: Rezept am Stueck setzen und wieder zuruecknehmen.
    using Kept = QPair<QString, RecipeState>;
    Kept keptRecipe() const { return {m_recipeId, m_recipe}; }
    void restoreRecipe(const Kept &kept);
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
    QVector<int> matchColours(QVector<Mesh> *meshes, const QVector<QColor> &palette); // Farben der Datei auf Spulen legen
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
    // Formen und Projekte
    Q_INVOKABLE void addShape(const QString &kind, double size);
    Q_INVOKABLE void addSign(const QString &text, double letter, bool loop, bool twoColours);
    Q_INVOKABLE bool saveProject(const QUrl &url);
    // Eigene Rezepte
    Q_INVOKABLE void saveRecipe(const QString &name);
    Q_INVOKABLE void deleteRecipe(const QString &id);
    // Rezept-Rennen
    Q_INVOKABLE void startRace(const QStringList &ids);
    Q_INVOKABLE void stopRace();
    // Pausen
    Q_INVOKABLE void addPause(int layer, bool color);
    Q_INVOKABLE void removePause(int index);
    // Werkstatt
    Q_INVOKABLE void addSpool(const QString &materialId, const QColor &color, double grams, double price);
    Q_INVOKABLE void setSpool(int index, double left, double price);
    Q_INVOKABLE void removeSpool(int index);
    Q_INVOKABLE void loadSpool(int index, int slot);
    Q_INVOKABLE void rateEntry(int index, const QString &rating);
    Q_INVOKABLE void removeEntry(int index);
    Q_INVOKABLE QVariantMap printCost() const; // cost -1: keine Spule im Lager hat einen Preis
    // Druckdoktor: Vorschlaege ansehen und uebernehmen
    Q_INVOKABLE QVariantList remedy(const QString &symptom) const;
    Q_INVOKABLE void applyRemedy(const QString &symptom);
    // Live
    Q_INVOKABLE void watchPrinter(const QString &host, const QString &secret);
    Q_INVOKABLE void unwatchPrinter();
    Q_INVOKABLE void printerCommand(const QString &what);
    // Kalibrieren
    Q_INVOKABLE QVariantMap calibration(const QString &kind) const;
    Q_INVOKABLE void sliceCalibration(const QString &kind);
    Q_INVOKABLE void saveTuning(const QString &key, double value);
    Q_INVOKABLE void clearTuning();
    // Vorschau
    Q_INVOKABLE double progressAtLayer(int layer) const;
    Q_INVOKABLE int layerAt(double progress) const;
    Q_INVOKABLE QVector3D nozzleAt(double progress) const;

    QVariantList pauses() const;
    QVariantList race() const { return m_race; }
    QVariantList spools() const;
    QVariantList logbook() const { return m_log; }
    QVariantMap live() const { return m_live; }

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
    void pausesChanged();
    void raceChanged();
    void raceFinished();
    void spoolsChanged();
    void logbookChanged();
    void liveChanged();
    void recentChanged();
    void sendingChanged();
    void toast(const QString &text, bool good);
    void sliceDone();
    void sliceFailed(const QString &message, const QString &details);
    void sent(bool started);

private:
    const Library::Printer &lib() const { return m_fit; } // schon an Duese und Platte angepasst
    void refit();
    void clearResult();
    QString tuningPath(const QString &materialId) const;
    QVariantMap tuning(const QString &materialId) const;
    void storeTuning(const QString &materialId, QVariantMap values, bool bed);
    QVariantMap describe(const QJsonObject &material) const;
    Slot makeSlot(const QString &materialId, const QColor &color) const;
    void invalidate();
    void run(SliceJob job, const QString &title);
    void updateBed();
    void saveSlots();
    void loadSlots();
    void setupWorkshop();
    void openProject(const QString &path);
    QVariantList ownRecipes() const;
    int spoolFor(const Slot &slot) const;
    void writePauses();
    void logPrint();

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
    QByteArray m_plain; // G-Code ohne Pausen
    QVector<PostProcess::Pause> m_pauses;
    std::vector<std::unique_ptr<Engine>> m_racers;
    QVariantList m_race, m_spools, m_log;
    QVector<double> m_gramsPer;
    bool m_newsWaiting = false;
    Library::Printer m_fit;
    Hardware m_hardware;
    bool m_logged = false, m_welcomed = false;
    Guide m_guide;
    Monitor m_monitor;
    QVariantMap m_live;
};
