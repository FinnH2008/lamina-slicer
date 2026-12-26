#pragma once
#include "core/GCode.h"
#include "core/Mesh.h"
#include <QImage>
#include <QQuick3DGeometry>
#include <QtQml/qqmlregistration.h>

class MeshGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Kommt aus der Szene")
public:
    explicit MeshGeometry(const Mesh &mesh);
    // UV0 = (Spule jetzt, Spule vorher). before leer = kein Farbwechsel zu zeigen.
    void setMesh(const Mesh &mesh, const QVector<quint8> &before = {});
};

// Druckwege als dachfoermige Straenge. UV0 = (Fortschritt 0..1, Rolle), UV1 = (Tempo 0..1, Farbe).
class ToolpathGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Kommt aus der Vorschau")
public:
    struct Buffers { QByteArray vertex, index; QVector3D lo, hi; };
    // warmth: je Schicht 0..1, landet im Nachkommateil der Rolle.
    static Buffers build(const GCodeDoc &doc, const QVector<float> &warmth = {});
    void setBuffers(const Buffers &b);
};
