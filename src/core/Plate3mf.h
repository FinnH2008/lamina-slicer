#pragma once
#include "Mesh.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>

// Druckplatte als 3MF fuer die Engine. Nur dieses Format traegt bemalte Dreiecke
// und wechselnde Schichthoehen.
class Plate3mf
{
public:
    // Netze liegen am Ursprung, at schiebt sie auf die Platte. Jedes Paar ist ein Koerper mit seiner Spule.
    void add(const QVector<QPair<Mesh, int>> &parts, const QVector3D &at, int slot,
             const QMap<QString, QString> &params, const QJsonArray &ranges, const QVector<double> &heights = {});
    bool save(const QString &path, const QJsonObject &machine, QString *error) const;

private:
    QByteArray m_meshes, m_objects, m_build, m_config, m_instances, m_ranges, m_heights;
    int m_id = 0, m_count = 0;
};
