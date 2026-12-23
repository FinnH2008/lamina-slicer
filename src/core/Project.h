#pragma once
#include "Mesh.h"
#include <QJsonObject>

// Projektdatei .lamina: ein ZIP aus projekt.json und den Modellen als STL.
struct Project {
    QJsonObject state;
    QVector<Mesh> meshes;

    bool save(const QString &path, QString *error) const;
    static bool load(const QString &path, Project *out, QString *error);
};
