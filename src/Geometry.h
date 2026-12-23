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
};

// Druckwege als dachfoermige Straenge. UV0 = (Fortschritt 0..1, Rolle), UV1 = (Tempo 0..1, Farbe).
class ToolpathGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Kommt aus der Vorschau")
public:
    struct Buffers { QByteArray vertex, index; QVector3D lo, hi; };
    static Buffers build(const GCodeDoc &doc);
    void setBuffers(const Buffers &b);
};

namespace Thumbnail {
struct Part { const Mesh *mesh; QMatrix4x4 transform; QColor color; };
QImage render(const QVector<Part> &parts, QSize size);
}
