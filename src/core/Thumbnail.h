#pragma once
#include "Mesh.h"
#include <QColor>
#include <QImage>

namespace Thumbnail {
struct Part { const Mesh *mesh; QMatrix4x4 transform; QColor color; };
QImage render(const QVector<Part> &parts, QSize size, float pitch = -62, float yaw = -35);
// Vier Ansichten auf einem Blatt, damit die KI das Teil von allen Seiten sieht.
QImage sheet(const Mesh &mesh, const QMatrix4x4 &transform, int size);
}
