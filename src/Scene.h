#pragma once
#include "Geometry.h"
#include "core/Engine.h"
#include <QAbstractListModel>
#include <QQuaternion>
#include <QTimer>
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
    Q_PROPERTY(QVariantMap report READ report NOTIFY reportChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
public:
    enum Roles { GeometryRole = Qt::UserRole + 1, NameRole, SlotRole, PosRole, RotRole, ScaleRole, SizeRole, FitsRole, UidRole, ZoneRole, CenterRole };

    struct Item {
        int uid = 0;
        QString name;
        std::shared_ptr<Mesh> mesh;
        std::shared_ptr<MeshGeometry> geometry;
        QQuaternion rot;
        float scale = 1, x = 0, y = 0; // x/y = Mitte der Grundflaeche
        int slot = 0;
        QMap<QString, QString> params; // eigene Werte nur fuer dieses Teil
        Zone zone;                     // aktiv, wenn to > from
        QVector3D lo, hi;              // gedreht und skaliert, ohne Verschiebung
        QVector3D size() const { return hi - lo; }
        QVector3D position() const { return {x - (lo.x() + hi.x()) / 2, y - (lo.y() + hi.y()) / 2, -lo.z()}; }
        QMatrix4x4 transform() const;
        void measure();
    };

    explicit Scene(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_items.size()); }
    int selected() const { return m_selected; }
    void setSelected(int i);
    QVariantMap current() const;
    QVariantMap report() const { return m_report; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    const QVector<Item> &items() const { return m_items; }
    void setBed(QSizeF bed, float height, bool towerCorner);
    void add(const QVector<Mesh> &meshes, const QVector<int> &slots_ = {}); // slots_ = Spule je Netz
    void restore(const QVector<Item> &items); // aus einer Projektdatei
    void limitSlots(int n);
    void dropSlot(int slot); // Spule ist weg, die dahinter ruecken auf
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
    Q_INVOKABLE void mirror(int i, int axis);
    Q_INVOKABLE void setSize(int i, int axis, double mm);
    Q_INVOKABLE void autoPose(int i);
    void turn(int uid, const QQuaternion &rot);
    Q_INVOKABLE void cut(int i, double z);      // z ab Platte in mm
    Q_INVOKABLE int fill(int i);                // Platte mit Kopien fuellen
    Q_INVOKABLE void setParam(int i, const QString &key, const QString &value); // leer = wie das Rezept
    Q_INVOKABLE void setZone(int i, double from, double to, const QString &infill, int slot);
    // Malen. Punkt und Normale im Koordinatensystem des Modells, wie View3D.pick sie liefert.
    // value: 0 = abwischen, n = Spule n. Radius in mm auf der Platte.
    Q_INVOKABLE void beginStroke(int i);
    Q_INVOKABLE void stroke(const QVector3D &at, const QVector3D &normal, double radius, int value);
    Q_INVOKABLE void endStroke();
    Q_INVOKABLE bool pour(int i, const QVector3D &at, const QVector3D &normal, double edge, int value); // edge = Knick in Grad, der aufhaelt
    Q_INVOKABLE void wipe(int i);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void checkpoint(); // vor einer zusammenhaengenden Aenderung (Ziehen, Regler)

signals:
    void changed();
    void selectedChanged();
    void landed(int index);
    void reportChanged();
    void notice(const QString &text, bool good);

private:
    bool fits(const Item &it) const;
    void touch(int i);
    bool valid(int i) const { return i >= 0 && i < m_items.size(); }
    void place();
    bool packs() const;
    void swapMesh(int i, const Mesh &mesh);
    void repaint(int i, const Mesh &mesh, const QVector<quint8> &before);
    Item make(const Mesh &mesh);
    void analyse();

    QVector<Item> m_items;
    QVector<QVector<Item>> m_undo;
    int m_selected = -1, m_next = 1;
    QSizeF m_bed{250, 250};
    float m_height = 250;
    bool m_tower = false;
    int m_stroke = -1; // Teil, auf dem gerade gemalt wird
    bool m_wet = false;
    QVector3D m_last;
    QTimer m_later;
    QVariantMap m_report;
    int m_reportRun = 0;
};
