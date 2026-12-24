#include "Guide.h"
#include "App.h"
#include "core/Thumbnail.h"

#include <QBuffer>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QtConcurrent>

namespace {
QJsonObject readManifest()
{
    QFile f(":/ai.json");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
QMatrix4x4 pose(const Scene::Item &it, const QQuaternion &rot)
{
    QMatrix4x4 m;
    m.rotate(rot);
    m.scale(it.scale);
    return m;
}
}

Guide::Guide(App *app) : QObject(app), m_app(app), m_manifest(readManifest()),
    m_brain(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/ki", m_manifest)
{
    // Der Download meldet sich sehr oft, die Anzeige braucht nur ganze Promille.
    connect(&m_brain, &Brain::changed, this, [this] {
        const int now = int(m_brain.progress() * 1000) + 2000 * m_brain.state();
        if (now != std::exchange(m_shown, now))
            emit aiChanged();
    });
    connect(&m_brain, &Brain::installed, this, [this] { emit m_app->toast(QStringLiteral("Die KI ist bereit. Du findest sie auf der Platte unter „Perfekt einstellen“."), true); });
    connect(&m_brain, &Brain::installFailed, this, [this](const QString &why) { emit m_app->toast(why, false); });
    connect(&m_brain, &Brain::answered, this, [this](const QByteArray &reply) {
        if (!m_busy)
            return;
        const auto in = Advisor::answer(reply, m_wish);
        if (!in)
            emit m_app->toast(QStringLiteral("Die KI hat nicht geantwortet. Der Vorschlag kommt aus den festen Regeln."), false);
        consider(in ? *in : Advisor::guess(m_file, m_wish, m_facts));
    });
}

bool Guide::roomy() const { return memory() >= m_manifest["memoryGb"].toDouble() * .93; } // Windows meldet immer etwas weniger

QString Guide::aiState() const
{
    return m_brain.state() == Brain::Ready ? "ready" : m_brain.state() == Brain::Loading ? "loading" : "none";
}

void Guide::installAi() { m_brain.install(); }
void Guide::pauseAi() { m_brain.pause(); }
void Guide::removeAi() { cancel(); m_brain.remove(); }

QVariantList Guide::kinds() const
{
    QVariantList l;
    for (const auto &k : Advisor::kinds())
        l << QVariantMap{{"value", k.id}, {"name", k.name}};
    return l;
}

QVariantMap Guide::insight() const
{
    if (!m_insight)
        return {};
    const auto &i = *m_insight;
    return {{"kind", i.kind}, {"name", i.name}, {"load", i.load}, {"fine", i.fine}, {"fit", i.fit}, {"hot", i.hot},
            {"bendy", i.bendy}, {"priority", i.priority}, {"ai", i.ai}, {"file", m_file}};
}

QVariantMap Guide::advice() const
{
    if (!m_insight)
        return {};
    QVariantList reasons;
    for (const auto &r : m_advice.reasons)
        reasons << QVariantMap{{"title", r.title}, {"why", r.why}};
    const auto m = m_app->library().material(m_advice.materialId);
    return {{"reasons", reasons}, {"material", m.isEmpty() ? QString() : m["brand"].toString() + " " + m["name"].toString()},
            {"materialWhy", m_advice.materialWhy}};
}

void Guide::reset()
{
    cancel();
    m_insight.reset();
    m_before.reset();
    m_sheet.clear();
    emit changed();
}

void Guide::cancel()
{
    ++m_run;
    if (std::exchange(m_busy, false))
        m_brain.quit();
    emit changed();
}

void Guide::look(const QString &wish)
{
    auto *scene = m_app->scene();
    if (scene->selected() < 0 && scene->count() > 0)
        scene->setSelected(0);
    if (scene->selected() < 0)
        return;
    cancel();
    const auto it = scene->items()[scene->selected()];
    const int run = m_run;
    m_uid = it.uid;
    m_slot = it.slot;
    m_file = it.name;
    m_wish = wish;
    m_busy = true;
    m_insight.reset();
    m_before.reset();
    m_sheet.clear();
    emit changed();

    struct Seen { Facts facts; QQuaternion best; QImage sheet; QString url; };
    QtConcurrent::run([it] {
        Seen s;
        const auto now = pose(it, it.rot);
        s.facts.shape = Analysis::of(*it.mesh, now);
        s.facts.size = it.size();
        s.facts.thin = Analysis::thinnest(*it.mesh, now);
        s.best = Analysis::bestPose(*it.mesh);
        s.facts.poseOverhang = Analysis::of(*it.mesh, pose(it, s.best)).overhang;
        s.sheet = Thumbnail::sheet(*it.mesh, now, 768);
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        s.sheet.save(&b, "PNG");
        s.url = "data:image/png;base64," + QString::fromLatin1(png.toBase64());
        return s;
    }).then(this, [this, run](const Seen &s) {
        if (run != m_run)
            return;
        m_facts = s.facts;
        m_pose = s.best;
        m_sheet = s.url;
        emit changed();
        if (m_brain.state() == Brain::Ready) {
            m_brain.ask(Advisor::question(s.sheet, m_file, m_wish, m_facts));
            return;
        }
        // Kurz stehen lassen, damit man sieht, was angeschaut wird.
        QTimer::singleShot(m_app->calm() ? 0 : 1500, this, [this, run] {
            if (run == m_run)
                consider(Advisor::guess(m_file, m_wish, m_facts));
        });
    });
}

void Guide::consider(const Insight &in)
{
    m_busy = false;
    m_insight = in;
    m_advice = Advisor::advise(in, m_facts, m_app->library(), m_app->loaded().value(m_slot, m_app->loaded().first()));
    emit changed();
}

void Guide::correct(const QString &key, const QVariant &v)
{
    if (!m_insight)
        return;
    auto in = *m_insight;
    if (key == "kind") {
        in.kind = v.toString();
        in.name.clear();
        in.fit = in.kind == "mechanical";
    } else if (key == "load")
        in.load = qBound(0, v.toInt(), 2);
    else if (key == "hot")
        in.hot = v.toBool();
    else if (key == "bendy")
        in.bendy = v.toBool();
    else if (key == "fit")
        in.fit = v.toBool();
    else if (key == "fine")
        in.fine = v.toBool();
    else if (key == "priority")
        in.priority = v.toString();
    m_before.reset();
    consider(in);
}

void Guide::apply()
{
    if (!m_insight || m_before)
        return;
    const auto before = m_app->keptRecipe();
    m_app->setRecipe(m_advice.recipe);
    m_app->setLayer(m_advice.layer);
    m_app->setSupports(m_advice.supports);
    m_app->setBrim(m_advice.brim);
    for (auto it = m_advice.params.begin(); it != m_advice.params.end(); ++it)
        m_app->setManual(it.key(), QString(it.value()).remove('%'));
    m_turned = false;
    auto *scene = m_app->scene();
    for (const auto &it : scene->items())
        if (m_advice.turn && it.uid == m_uid) {
            m_oldPose = it.rot;
            m_turned = true;
        }
    if (m_turned)
        scene->turn(m_uid, m_pose);
    m_before = before;
    emit changed();
}

void Guide::revert()
{
    if (!m_before)
        return;
    m_app->restoreRecipe(*m_before);
    if (m_turned)
        m_app->scene()->turn(m_uid, m_oldPose);
    m_before.reset();
    emit changed();
}

void Guide::useMaterial()
{
    if (!m_insight || m_advice.materialId.isEmpty())
        return;
    m_app->setSlotMaterial(m_slot < m_app->loaded().size() ? m_slot : 0, m_advice.materialId);
    m_before.reset();
    consider(*m_insight);
}
