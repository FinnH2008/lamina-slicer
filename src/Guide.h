#pragma once
#include "core/Advisor.h"
#include "core/Brain.h"
#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include <optional>

class App;

// Der Berater: schaut sich das gewaehlte Teil an und schlaegt Druckwerte vor.
class Guide : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("App.guide")
    Q_PROPERTY(bool possible READ possible CONSTANT)     // laeuft die KI auf diesem System?
    Q_PROPERTY(bool roomy READ roomy CONSTANT)           // genug Arbeitsspeicher?
    Q_PROPERTY(double memory READ memory CONSTANT)
    Q_PROPERTY(double gigabytes READ gigabytes CONSTANT)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString aiState READ aiState NOTIFY aiChanged) // none, loading, ready
    Q_PROPERTY(double aiProgress READ aiProgress NOTIFY aiChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QVariantMap insight READ insight NOTIFY changed)
    Q_PROPERTY(QVariantMap advice READ advice NOTIFY changed)
    Q_PROPERTY(QString sheet READ sheet NOTIFY changed)
    Q_PROPERTY(bool canRevert READ canRevert NOTIFY changed)
    Q_PROPERTY(QVariantList kinds READ kinds CONSTANT)
public:
    explicit Guide(App *app);
    bool possible() const { return Brain::available(); }
    bool roomy() const;
    double memory() const { return Brain::memoryGb(); }
    double gigabytes() const { return m_brain.bytes() / 1e9; }
    QString model() const { return m_manifest["name"].toString(); }
    QString aiState() const;
    double aiProgress() const { return m_brain.progress(); }
    bool busy() const { return m_busy; }
    QVariantMap insight() const;
    QVariantMap advice() const;
    QString sheet() const { return m_sheet; }
    bool canRevert() const { return m_before.has_value(); }
    QVariantList kinds() const;

    Q_INVOKABLE void installAi();
    Q_INVOKABLE void pauseAi();
    Q_INVOKABLE void removeAi();
    Q_INVOKABLE void look(const QString &wish);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void correct(const QString &key, const QVariant &value);
    Q_INVOKABLE void apply();
    Q_INVOKABLE void revert();
    Q_INVOKABLE void useMaterial();
    Q_INVOKABLE void reset();

signals:
    void aiChanged();
    void changed();

private:
    void consider(const Insight &in);
    App *m_app;
    QJsonObject m_manifest;
    Brain m_brain;
    std::optional<Insight> m_insight;
    Advice m_advice;
    Facts m_facts;
    QString m_file, m_wish, m_sheet;
    std::optional<QPair<QString, RecipeState>> m_before;
    QQuaternion m_pose, m_oldPose;
    bool m_busy = false, m_turned = false;
    int m_run = 0, m_uid = 0, m_shown = -1, m_slot = 0;
};
