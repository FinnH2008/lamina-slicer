#pragma once
#include <QMatrix4x4>
#include <QString>
#include <QVector3D>
#include <QVector>

// Dreiecksnetz als flache Liste: je drei Punkte ein Dreieck.
struct Mesh {
    QString name;
    QVector<QVector3D> v;

    qsizetype triangles() const { return v.size() / 3; }
    void bounds(QVector3D *lo, QVector3D *hi, const QMatrix4x4 &m = {}) const;
    double volume() const;               // mm3, Vorzeichen egal
    QVector3D bestDown() const;          // Normale der groessten zusammenhaengend ebenen Auflage
    bool writeStl(const QString &path, const QMatrix4x4 &m, QString *error) const;

    static QVector<Mesh> load(const QString &path, QString *error);
    static Mesh box(const QString &name, float x, float y, float z);
};
