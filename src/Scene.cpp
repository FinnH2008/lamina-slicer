#include "Scene.h"
#include "core/Analysis.h"
#include "core/Paint.h"
#include "core/Shape.h"

#include <QtConcurrent>
#include <QtMath>
#include <QQmlEngine>
#include <algorithm>
#include <numeric>

Scene::Scene(QObject *parent) : QAbstractListModel(parent)
{
    m_later.setSingleShot(true);
    m_later.setInterval(220);
    connect(&m_later, &QTimer::timeout, this, &Scene::analyse);
    connect(this, &Scene::changed, &m_later, qOverload<>(&QTimer::start));
}

QMatrix4x4 Scene::Item::transform() const
{
    QMatrix4x4 m;
    m.translate(position());
    m.rotate(rot);
    m.scale(scale);
    return m;
}

void Scene::Item::measure()
{
    QMatrix4x4 m;
    m.rotate(rot);
    m.scale(scale);
    mesh->bounds(&lo, &hi, m);
}

QHash<int, QByteArray> Scene::roleNames() const
{
    return {{GeometryRole, "geometry"}, {NameRole, "name"}, {SlotRole, "slot"}, {PosRole, "pos"},
            {RotRole, "rot"}, {ScaleRole, "factor"}, {SizeRole, "size"}, {FitsRole, "fits"}, {UidRole, "uid"}, {ZoneRole, "zone"}, {CenterRole, "center"}};
}

QVariant Scene::data(const QModelIndex &index, int role) const
{
    if (!valid(index.row()))
        return {};
    const auto &it = m_items[index.row()];
    switch (role) {
    case GeometryRole: return QVariant::fromValue<QObject *>(it.geometry.get());
    case NameRole: return it.name;
    case SlotRole: return it.slot;
    case PosRole: return it.position();
    case RotRole: return it.rot;
    case ScaleRole: return it.scale;
    case SizeRole: return it.size();
    case FitsRole: return fits(it);
    case UidRole: return it.uid;
    case CenterRole: return QVector3D(it.x, it.y, 0);
    case ZoneRole: return QVariantMap{{"from", it.zone.from}, {"to", it.zone.to}, {"slot", it.zone.slot}};
    }
    return {};
}

QVariantMap Scene::current() const
{
    if (!valid(m_selected))
        return {};
    const auto &it = m_items[m_selected];
    return {{"name", it.name}, {"x", it.x}, {"y", it.y}, {"scale", it.scale}, {"slot", it.slot},
            {"w", it.size().x()}, {"d", it.size().y()}, {"h", it.size().z()}, {"fits", fits(it)},
            {"triangles", it.mesh->triangles()}, {"painted", it.mesh->painted()},
            {"infill", it.params.value("sparse_infill_density").remove('%')}, {"walls", it.params.value("wall_loops")},
            {"zoneFrom", it.zone.from}, {"zoneTo", it.zone.to}, {"zoneSlot", it.zone.slot},
            {"zoneInfill", it.zone.params.value("sparse_infill_density").remove('%')}};
}

bool Scene::fits(const Item &it) const
{
    const auto s = it.size() / 2;
    constexpr float e = .01f;
    return it.x - s.x() >= -e && it.y - s.y() >= -e && it.x + s.x() <= m_bed.width() + e
        && it.y + s.y() <= m_bed.height() + e && it.size().z() <= m_height + e;
}

bool Scene::allFit() const
{
    return std::all_of(m_items.begin(), m_items.end(), [this](const Item &i) { return fits(i); });
}

void Scene::setSelected(int i)
{
    i = valid(i) ? i : -1;
    if (i == m_selected)
        return;
    m_selected = i;
    emit selectedChanged();
    emit changed();
}

void Scene::checkpoint()
{
    m_undo.append(m_items);
    if (m_undo.size() > 40)
        m_undo.removeFirst();
    emit changed();
}

void Scene::undo()
{
    if (m_undo.isEmpty())
        return;
    auto old = m_undo.takeLast();
    const auto gone = m_items; // lebt, bis die Ansicht umgehaengt hat
    // Geometrie, die gerade niemand zeigte, laedt Quick3D nicht erneut hoch, und ein Pinselstrich
    // hat sie womoeglich veraendert. Deshalb frisch anlegen.
    for (auto &it : old) {
        const bool shown = std::any_of(gone.begin(), gone.end(), [&it](const Item &g) { return g.geometry == it.geometry && g.mesh == it.mesh; });
        if (!shown)
            it.geometry = make(*it.mesh).geometry;
    }
    // Dieselben Teile bleiben stehen, nur ihre Werte springen zurueck.
    const bool same = std::equal(old.begin(), old.end(), m_items.begin(), m_items.end(), [](const Item &a, const Item &b) { return a.uid == b.uid; });
    if (same) {
        m_items = old;
        if (count())
            emit dataChanged(index(0), index(count() - 1));
    } else {
        beginResetModel();
        m_items = old;
        endResetModel();
    }
    m_selected = qMin(m_selected, count() - 1);
    emit selectedChanged();
    emit changed();
}

void Scene::touch(int i)
{
    emit dataChanged(index(i), index(i));
    emit changed();
}

void Scene::setBed(QSizeF bed, float height, bool towerCorner)
{
    const bool resized = bed != m_bed;
    m_bed = bed;
    m_height = height;
    m_tower = towerCorner;
    if (resized)
        place();
    if (count())
        emit dataChanged(index(0), index(count() - 1));
    emit changed();
}

void Scene::add(const QVector<Mesh> &meshes, const QVector<int> &slots_)
{
    if (meshes.isEmpty())
        return;
    checkpoint();
    const int from = count();
    beginInsertRows({}, from, from + int(meshes.size()) - 1);
    for (const auto &m : meshes) {
        m_items << make(m);
        m_items.last().slot = slots_.value(m_items.size() - 1 - from);
    }
    endInsertRows();
    place();
    setSelected(count() - 1);
    for (int i = from; i < count(); ++i)
        emit landed(i);
}

void Scene::limitSlots(int n)
{
    for (int i = 0; i < count(); ++i)
        if (m_items[i].slot >= n) {
            m_items[i].slot = 0;
            m_items[i].zone.slot = -1;
            touch(i);
        }
}

void Scene::dropSlot(int slot)
{
    for (int i = 0; i < count(); ++i) {
        auto &it = m_items[i];
        if (it.slot >= slot && it.slot > 0)
            it.slot = it.slot == slot ? 0 : it.slot - 1;
        if (it.zone.slot >= slot)
            it.zone.slot = it.zone.slot == slot ? -1 : it.zone.slot - 1;
        if (it.mesh->painted()) {
            Mesh m = *it.mesh;
            for (auto &c : m.paint)
                if (c > slot)
                    c = c == slot + 1 ? 0 : c - 1;
            repaint(i, m, {});
        }
        touch(i);
    }
}

void Scene::repaint(int i, const Mesh &mesh, const QVector<quint8> &before)
{
    // Das Netz wird ersetzt statt geaendert: Rueckgaengig, Kopien und die Analyse teilen sich das alte.
    m_items[i].mesh = std::make_shared<Mesh>(mesh);
    m_items[i].geometry = std::make_shared<MeshGeometry>(mesh);
    QQmlEngine::setObjectOwnership(m_items[i].geometry.get(), QQmlEngine::CppOwnership);
    if (!before.isEmpty())
        m_items[i].geometry->setMesh(mesh, before);
}

void Scene::beginStroke(int i)
{
    m_stroke = valid(i) ? i : -1;
    m_wet = false;
}

void Scene::stroke(const QVector3D &at, const QVector3D &normal, double radius, int value)
{
    if (!valid(m_stroke) || !(radius > 0) || value < 0 || value > 17)
        return;
    const float scale = m_items[m_stroke].scale;
    const float r = float(radius) / scale;
    // Ueber eine Luecke zwischen zwei Teilen einer Oberflaeche wird nicht hinweggemalt.
    const auto from = m_wet && (at - m_last).length() < r * 6 ? m_last : at;
    if (m_wet && (at - m_last).length() < r * .15f)
        return;
    Mesh m = *m_items[m_stroke].mesh;
    const bool changed = Paint::brush(&m, from, at, normal, r, qMax(r / 4, .3f / scale), quint8(value));
    m_last = at;
    if (!m_wet) {
        checkpoint();
        m_wet = true;
    }
    const auto shared = std::count_if(m_items.begin(), m_items.end(), [this](const Item &i) { return i.geometry == m_items[m_stroke].geometry; });
    if (shared > 1) { // eine Kopie soll nicht mitgefaerbt werden
        repaint(m_stroke, m, {});
        emit dataChanged(index(m_stroke), index(m_stroke), {GeometryRole});
    } else if (changed) {
        // Sonst bleibt das Geometrie-Objekt dasselbe: ein neues trifft der Mauszeiger erst im naechsten Bild.
        m_items[m_stroke].mesh = std::make_shared<Mesh>(m);
        m_items[m_stroke].geometry->setMesh(m);
    }
}

void Scene::endStroke()
{
    const int i = m_stroke;
    m_stroke = -1;
    if (m_wet && valid(i))
        touch(i);
    m_wet = false;
}

bool Scene::pour(int i, const QVector3D &at, const QVector3D &normal, double edge, int value)
{
    if (!valid(i) || value < 0 || value > 17)
        return false;
    Mesh m = *m_items[i].mesh;
    m.paint.resize(m.triangles(), 0);
    const auto before = m.paint;
    if (!Paint::flood(&m, at, normal, float(qBound(1., edge, 180.)), quint8(value)))
        return false;
    checkpoint();
    repaint(i, m, before);
    touch(i);
    return true;
}

void Scene::wipe(int i)
{
    if (!valid(i) || !m_items[i].mesh->painted())
        return;
    checkpoint();
    Mesh m = *m_items[i].mesh;
    const auto before = m.paint;
    m.paint.fill(0);
    repaint(i, m, before);
    touch(i);
}

void Scene::remove(int i)
{
    if (!valid(i))
        return;
    checkpoint();
    beginRemoveRows({}, i, i);
    m_items.removeAt(i);
    endRemoveRows();
    m_selected = -1;
    emit selectedChanged();
    emit changed();
}

void Scene::clear()
{
    if (m_items.isEmpty())
        return;
    checkpoint();
    beginResetModel();
    m_items.clear();
    endResetModel();
    m_selected = -1;
    emit selectedChanged();
    emit changed();
}

void Scene::duplicate(int i)
{
    if (!valid(i))
        return;
    checkpoint();
    Item it = m_items[i];
    it.uid = m_next++;
    beginInsertRows({}, count(), count());
    m_items << it;
    endInsertRows();
    place();
    setSelected(count() - 1);
    emit landed(count() - 1);
}

void Scene::move(int i, double x, double y)
{
    if (!valid(i) || !qIsFinite(x) || !qIsFinite(y))
        return;
    auto &it = m_items[i];
    const auto s = it.size() / 2;
    const auto clamp = [](double v, double half, double max) {
        return half * 2 > max ? max / 2 : qBound(half, v, max - half);
    };
    it.x = float(clamp(x, s.x(), m_bed.width()));
    it.y = float(clamp(y, s.y(), m_bed.height()));
    touch(i);
}

void Scene::rotate(int i, int axis, double degrees)
{
    if (!valid(i))
        return;
    checkpoint();
    auto &it = m_items[i];
    it.rot = (QQuaternion::fromAxisAndAngle(axis == 0, axis == 1, axis == 2, float(degrees)) * it.rot).normalized();
    it.measure();
    move(i, it.x, it.y);
}

void Scene::setScale(int i, double scale)
{
    if (!valid(i) || !qIsFinite(scale))
        return;
    auto &it = m_items[i];
    it.scale = float(qBound(.01, scale, 100.));
    it.measure();
    move(i, it.x, it.y);
}

void Scene::setSlot(int i, int slot)
{
    if (!valid(i))
        return;
    m_items[i].slot = slot;
    touch(i);
}

void Scene::layFlat(int i)
{
    if (!valid(i))
        return;
    checkpoint();
    auto &it = m_items[i];
    it.rot = QQuaternion::rotationTo(it.mesh->bestDown(), {0, 0, -1});
    it.measure();
    move(i, it.x, it.y);
}

void Scene::arrange()
{
    if (m_items.isEmpty())
        return;
    checkpoint();
    place();
}

void Scene::place()
{
    // Regalpackung nach Tiefe, danach mittig auf die Platte geschoben.
    if (m_items.isEmpty())
        return;
    constexpr float gap = 6;
    const float w = float(m_bed.width()) - 6;
    QVector<int> order(count());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [this](int a, int b) { return m_items[a].size().y() > m_items[b].size().y(); });
    float x = 0, y = 0, row = 0, usedW = 0;
    QVector<QPointF> at(count());
    for (int i : order) {
        const auto s = m_items[i].size();
        if (x > 0 && x + s.x() > w) {
            y += row + gap;
            x = row = 0;
        }
        at[i] = {x, y};
        x += s.x() + gap;
        row = qMax(row, s.y());
        usedW = qMax(usedW, x - gap);
    }
    const float usedH = y + row;
    // Der Reinigungsturm steht hinten rechts, dort bleibt bei Mehrfarbdruck Platz.
    const float depth = float(m_bed.height()) - (m_tower && usedH < m_bed.height() - 56 ? 50 : 0);
    for (int i = 0; i < count(); ++i) {
        auto &it = m_items[i];
        it.x = float(at[i].x()) + it.size().x() / 2 + (float(m_bed.width()) - usedW) / 2;
        it.y = float(at[i].y()) + it.size().y() / 2 + (depth - usedH) / 2;
    }
    emit dataChanged(index(0), index(count() - 1));
    emit changed();
}

Scene::Item Scene::make(const Mesh &m)
{
    Item it;
    it.uid = m_next++;
    it.name = m.name;
    it.mesh = std::make_shared<Mesh>(m);
    it.geometry = std::make_shared<MeshGeometry>(m);
    QQmlEngine::setObjectOwnership(it.geometry.get(), QQmlEngine::CppOwnership);
    it.measure();
    return it;
}

void Scene::restore(const QVector<Item> &items)
{
    checkpoint();
    beginResetModel();
    m_items.clear();
    for (const auto &i : items) {
        auto it = make(*i.mesh);
        it.name = i.name;
        it.rot = i.rot;
        it.scale = i.scale;
        it.x = i.x;
        it.y = i.y;
        it.slot = i.slot;
        it.params = i.params;
        it.zone = i.zone;
        it.measure();
        m_items << it;
    }
    endResetModel();
    m_selected = -1;
    emit selectedChanged();
    emit changed();
}

void Scene::swapMesh(int i, const Mesh &mesh)
{
    const auto fresh = make(mesh);
    m_items[i].mesh = fresh.mesh;
    m_items[i].geometry = fresh.geometry;
    m_items[i].measure();
    move(i, m_items[i].x, m_items[i].y);
}

void Scene::mirror(int i, int axis)
{
    if (!valid(i) || axis < 0 || axis > 2)
        return;
    checkpoint();
    // Gespiegelt wird entlang der Plattenachsen, nicht entlang der Dateiachsen.
    auto &it = m_items[i];
    Mesh turned = *it.mesh;
    for (auto &p : turned.v)
        p = it.rot.rotatedVector(p);
    it.rot = {};
    swapMesh(i, Shape::mirrored(turned, axis));
}

void Scene::setSize(int i, int axis, double mm)
{
    if (!valid(i) || axis < 0 || axis > 2 || !(mm > 0) || m_items[i].size()[axis] <= 0)
        return;
    checkpoint();
    setScale(i, m_items[i].scale * mm / m_items[i].size()[axis]);
}

void Scene::turn(int uid, const QQuaternion &rot)
{
    for (int k = 0; k < count(); ++k)
        if (m_items[k].uid == uid) {
            checkpoint();
            m_items[k].rot = rot;
            m_items[k].measure();
            move(k, m_items[k].x, m_items[k].y);
        }
}

void Scene::autoPose(int i)
{
    if (!valid(i))
        return;
    const auto mesh = m_items[i].mesh;
    const int uid = m_items[i].uid;
    QtConcurrent::run([mesh] { return Analysis::bestPose(*mesh); }).then(this, [this, uid](const QQuaternion &q) {
        for (int k = 0; k < count(); ++k)
            if (m_items[k].uid == uid) {
                checkpoint();
                m_items[k].rot = q;
                m_items[k].measure();
                move(k, m_items[k].x, m_items[k].y);
                emit notice(QStringLiteral("So braucht das Teil am wenigsten Stützen."), true);
            }
    });
}

void Scene::cut(int i, double z)
{
    if (!valid(i) || !(z > .2) || z > m_items[i].size().z() - .2) {
        emit notice(QStringLiteral("Der Schnitt muss durch das Teil gehen."), false);
        return;
    }
    const auto old = m_items[i];
    QMatrix4x4 t;
    t.rotate(old.rot);
    t.scale(old.scale);
    const auto h = Shape::cut(*old.mesh, t, float(z) + old.lo.z());
    if (h.lower.v.isEmpty() || h.upper.v.isEmpty())
        return;
    checkpoint();
    beginRemoveRows({}, i, i);
    m_items.removeAt(i);
    endRemoveRows();
    beginInsertRows({}, count(), count() + 1);
    for (const auto *m : {&h.lower, &h.upper}) {
        auto it = make(*m);
        it.slot = old.slot;
        it.params = old.params;
        it.x = old.x;
        it.y = old.y;
        m_items << it;
    }
    endInsertRows();
    place();
    setSelected(count() - 1);
    emit landed(count() - 2);
    emit landed(count() - 1);
}

bool Scene::packs() const
{
    // Alles auf der Platte und nichts uebereinander?
    for (int a = 0; a < count(); ++a) {
        if (!fits(m_items[a]))
            return false;
        for (int b = 0; b < a; ++b) {
            const auto &p = m_items[a], &q = m_items[b];
            if (qAbs(p.x - q.x) < (p.size().x() + q.size().x()) / 2 && qAbs(p.y - q.y) < (p.size().y() + q.size().y()) / 2)
                return false;
        }
    }
    return true;
}

int Scene::fill(int i)
{
    if (!valid(i))
        return 0;
    checkpoint();
    beginResetModel();
    QSignalBlocker quiet(this);
    const auto before = m_items;
    const auto src = m_items[i];
    int added = 0;
    while (count() < 120) {
        const auto last = m_items;
        auto it = src;
        it.uid = m_next++;
        m_items << it;
        place();
        if (!packs()) {
            m_items = last;
            break;
        }
        ++added;
    }
    if (!added)
        m_items = before;
    quiet.unblock();
    endResetModel();
    emit selectedChanged();
    emit changed();
    emit notice(added ? QStringLiteral("%1 Kopien dazugelegt.").arg(added) : QStringLiteral("Mehr passt nicht auf die Platte."), added > 0);
    return added;
}

void Scene::setParam(int i, const QString &key, const QString &value)
{
    if (!valid(i) || (key != "wall_loops" && key != "sparse_infill_density"))
        return;
    if (value.isEmpty())
        m_items[i].params.remove(key);
    else
        m_items[i].params[key] = value;
    touch(i);
}

void Scene::setZone(int i, double from, double to, const QString &infill, int slot)
{
    if (!valid(i))
        return;
    auto &z = m_items[i].zone;
    z = {};
    if (to > from) {
        z.from = qMax(0., from);
        z.to = to;
        z.slot = slot;
        if (!infill.isEmpty())
            z.params["sparse_infill_density"] = infill + "%";
    }
    touch(i);
}

void Scene::analyse()
{
    const int run = ++m_reportRun;
    if (!valid(m_selected)) {
        m_report = {};
        emit reportChanged();
        return;
    }
    const auto it = m_items[m_selected];
    QtConcurrent::run([it] {
        QMatrix4x4 m;
        m.rotate(it.rot);
        m.scale(it.scale);
        return Analysis::of(*it.mesh, m);
    }).then(this, [this, run](const Analysis &a) {
        if (run != m_reportRun)
            return;
        const bool wobbly = a.contact < 60 || a.height * a.height > a.contact * 40;
        m_report = {{"overhang", a.overhang}, {"contact", a.contact}, {"volume", a.volume}, {"height", a.height},
                    {"open", a.openEdges}, {"needsSupport", a.overhang > 15}, {"wobbly", wobbly}};
        emit reportChanged();
    });
}
