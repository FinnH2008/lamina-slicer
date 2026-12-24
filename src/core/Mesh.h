#pragma once
#include <QColor>
#include <QMatrix4x4>
#include <QString>
#include <QVector3D>
#include <QVector>
#include <algorithm>

// Dreiecksnetz als flache Liste: je drei Punkte ein Dreieck.
struct Mesh {
    QString name;
    QVector<QVector3D> v;
    QVector<quint8> paint {}; // je Dreieck: 0 = Farbe des Teils, n = Spule n. Leer = nicht bemalt.

    qsizetype triangles() const { return v.size() / 3; }
    void bounds(QVector3D *lo, QVector3D *hi, const QMatrix4x4 &m = {}) const;
    double volume() const;               // mm3, Vorzeichen egal
    QVector3D bestDown() const;          // Normale der groessten zusammenhaengend ebenen Auflage
    bool writeStl(const QString &path, const QMatrix4x4 &m, QString *error) const;

    bool painted() const { return std::any_of(paint.cbegin(), paint.cend(), [](quint8 c) { return c != 0; }); }

    // Was eine Datei ausser der Form mitbringt. paint zeigt dann auf palette, 1 = erste Farbe.
    struct Extras {
        QVector<QColor> palette;
        bool leftOut = false; // Modifikatoren oder Abzugskoerper, die Lamina nicht kennt
    };
    static QVector<Mesh> load(const QString &path, QString *error, Extras *extras = nullptr);
    static Mesh box(const QString &name, float x, float y, float z);
};
