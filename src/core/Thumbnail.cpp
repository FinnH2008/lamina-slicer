#include "Thumbnail.h"

#include <QPainter>
#include <QtMath>

QImage Thumbnail::render(const QVector<Part> &parts, QSize size, float pitch, float yaw)
{
    // Kleiner Rasterizer mit Tiefenpuffer: laeuft ohne Fenster und ohne Grafikkarte.
    QMatrix4x4 view;
    view.rotate(pitch, 1, 0, 0);
    view.rotate(yaw, 0, 0, 1);
    QVector3D lo(1e9f, 1e9f, 1e9f), hi = -lo;
    for (const auto &p : parts) {
        QVector3D a, b;
        p.mesh->bounds(&a, &b, view * p.transform);
        lo = {qMin(lo.x(), a.x()), qMin(lo.y(), a.y()), qMin(lo.z(), a.z())};
        hi = {qMax(hi.x(), b.x()), qMax(hi.y(), b.y()), qMax(hi.z(), b.z())};
    }
    QImage img(size, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    if (parts.isEmpty())
        return img;
    const float s = .9f * qMin(size.width() / qMax(1e-3f, hi.x() - lo.x()), size.height() / qMax(1e-3f, hi.y() - lo.y()));
    const auto c = (lo + hi) / 2;
    QVector<float> depth(size.width() * size.height(), -1e9f);
    const auto light = QVector3D(-.4f, .7f, .6f).normalized();
    for (const auto &p : parts) {
        const auto m = view * p.transform;
        for (qsizetype i = 0; i + 2 < p.mesh->v.size(); i += 3) {
            QVector3D t[3];
            for (int k = 0; k < 3; ++k) {
                const auto q = m.map(p.mesh->v[i + k]) - c;
                t[k] = {q.x() * s + size.width() / 2.f, size.height() / 2.f - q.y() * s, q.z()};
            }
            const float area = (t[1].x() - t[0].x()) * (t[2].y() - t[0].y()) - (t[2].x() - t[0].x()) * (t[1].y() - t[0].y());
            if (qAbs(area) < 1e-6f)
                continue;
            auto n = QVector3D::crossProduct(m.mapVector(p.mesh->v[i + 1] - p.mesh->v[i]),
                                             m.mapVector(p.mesh->v[i + 2] - p.mesh->v[i])).normalized();
            const float l = .45f + .55f * qMax(0.f, qAbs(QVector3D::dotProduct(n, light)));
            const int paint = p.mesh->paint.value(i / 3);
            const auto base = paint > 0 && paint <= p.spools.size() ? p.spools[paint - 1] : p.color;
            const QRgb col = QColor::fromRgbF(base.redF() * l, base.greenF() * l, base.blueF() * l).rgb();
            const int x0 = qMax(0, qFloor(qMin(t[0].x(), qMin(t[1].x(), t[2].x()))));
            const int x1 = qMin(size.width() - 1, qCeil(qMax(t[0].x(), qMax(t[1].x(), t[2].x()))));
            const int y0 = qMax(0, qFloor(qMin(t[0].y(), qMin(t[1].y(), t[2].y()))));
            const int y1 = qMin(size.height() - 1, qCeil(qMax(t[0].y(), qMax(t[1].y(), t[2].y()))));
            for (int y = y0; y <= y1; ++y) {
                auto *row = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = x0; x <= x1; ++x) {
                    const float px = x + .5f, py = y + .5f;
                    const float u = ((t[1].x() - px) * (t[2].y() - py) - (t[2].x() - px) * (t[1].y() - py)) / area;
                    const float v = ((t[2].x() - px) * (t[0].y() - py) - (t[0].x() - px) * (t[2].y() - py)) / area;
                    const float w = 1 - u - v;
                    if (u < 0 || v < 0 || w < 0)
                        continue;
                    const float z = u * t[0].z() + v * t[1].z() + w * t[2].z();
                    float &d = depth[y * size.width() + x];
                    if (z > d) {
                        d = z;
                        row[x] = col;
                    }
                }
            }
        }
    }
    return img;
}

QImage Thumbnail::sheet(const Mesh &mesh, const QMatrix4x4 &transform, int size)
{
    QImage img(size, size, QImage::Format_RGB32);
    img.fill(QColor("#F4F4F2"));
    QPainter p(&img);
    const int h = size / 2;
    const QVector<Part> part{{&mesh, transform, QColor("#E8853A")}};
    const float views[4][2] = {{-62, -35}, {-62, 145}, {-90, 0}, {0, 0}}; // schraeg vorn, schraeg hinten, vorn, oben
    for (int i = 0; i < 4; ++i)
        p.drawImage(i % 2 * h, i / 2 * h, render(part, {h, h}, views[i][0], views[i][1]));
    p.setPen(QPen(QColor("#B8B8B4"), 2));
    p.drawLine(h, 0, h, size);
    p.drawLine(0, h, size, h);
    return img;
}
