#include "Scene.h"

#include <QtMath>
#include <QQmlEngine>
#include <algorithm>
#include <numeric>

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
            {RotRole, "rot"}, {ScaleRole, "factor"}, {SizeRole, "size"}, {FitsRole, "fits"}, {UidRole, "uid"}};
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
            {"triangles", it.mesh->triangles()}};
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
    beginResetModel();
    m_items = m_undo.takeLast();
    endResetModel();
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

void Scene::add(const QVector<Mesh> &meshes)
{
    if (meshes.isEmpty())
        return;
    checkpoint();
    const int from = count();
    beginInsertRows({}, from, from + int(meshes.size()) - 1);
    for (const auto &m : meshes) {
        Item it;
        it.uid = m_next++;
        it.name = m.name;
        it.mesh = std::make_shared<Mesh>(m);
        it.geometry = std::make_shared<MeshGeometry>(m);
        QQmlEngine::setObjectOwnership(it.geometry.get(), QQmlEngine::CppOwnership);
        it.measure();
        m_items << it;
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
            touch(i);
        }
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
