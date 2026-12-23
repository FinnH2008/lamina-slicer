#pragma once
#include "Geometry.h"
#include <QAbstractListModel>
#include <QQuaternion>
#include <memory>

// Modelle auf der Druckplatte, in Millimetern, z zeigt nach oben.
class Scene : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("App.scene")
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int selected READ selected WRITE setSelected NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
public:
    enum Roles { GeometryRole = Qt::UserRole + 1, NameRole, SlotRole, PosRole, RotRole, ScaleRole, SizeRole, FitsRole, UidRole };

    struct Item {
        int uid = 0;
        QString name;
        std::shared_ptr<Mesh> mesh;
        std::shared_ptr<MeshGeometry> geometry;
        QQuaternion rot;
        float scale = 1, x = 0, y = 0; // x/y = Mitte der Grundflaeche
        int slot = 0;
        QVector3D lo, hi;              // gedreht und skaliert, ohne Verschiebung
        QVector3D size() const { return hi - lo; }
        QVector3D position() const { return {x - (lo.x() + hi.x()) / 2, y - (lo.y() + hi.y()) / 2, -lo.z()}; }
        QMatrix4x4 transform() const;
        void measure();
    };

    explicit Scene(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_items.size()); }
    int selected() const { return m_selected; }
    void setSelected(int i);
    QVariantMap current() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    const QVector<Item> &items() const { return m_items; }
    void setBed(QSizeF bed, float height, bool towerCorner);
    void add(const QVector<Mesh> &meshes);
    void limitSlots(int n);
    bool allFit() const;

    Q_INVOKABLE void remove(int i);
    Q_INVOKABLE void duplicate(int i);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void move(int i, double x, double y);
    Q_INVOKABLE void rotate(int i, int axis, double degrees);
    Q_INVOKABLE void setScale(int i, double scale);
    Q_INVOKABLE void setSlot(int i, int slot);
    Q_INVOKABLE void layFlat(int i);
    Q_INVOKABLE void arrange();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void checkpoint(); // vor einer zusammenhaengenden Aenderung (Ziehen, Regler)

signals:
    void changed();
    void selectedChanged();
    void landed(int index);

private:
    bool fits(const Item &it) const;
    void touch(int i);
    bool valid(int i) const { return i >= 0 && i < m_items.size(); }
    void place();

    QVector<Item> m_items;
    QVector<QVector<Item>> m_undo;
    int m_selected = -1, m_next = 1;
    QSizeF m_bed{250, 250};
    float m_height = 250;
    bool m_tower = false;
};
