#include "Geometry.h"

#include <QtMath>
#include <cstring>

MeshGeometry::MeshGeometry(const Mesh &mesh)
{
    QByteArray d(mesh.v.size() * 6 * qsizetype(sizeof(float)), Qt::Uninitialized);
    auto *f = reinterpret_cast<float *>(d.data());
    for (qsizetype i = 0; i + 2 < mesh.v.size(); i += 3) {
        const auto n = QVector3D::crossProduct(mesh.v[i + 1] - mesh.v[i], mesh.v[i + 2] - mesh.v[i]).normalized();
        for (int k = 0; k < 3; ++k) {
            const auto &p = mesh.v[i + k];
            *f++ = p.x(); *f++ = p.y(); *f++ = p.z();
            *f++ = n.x(); *f++ = n.y(); *f++ = n.z();
        }
    }
    QVector3D lo, hi;
    mesh.bounds(&lo, &hi);
    setStride(24);
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 12, Attribute::F32Type);
    setVertexData(d);
    setBounds(lo, hi);
}

ToolpathGeometry::Buffers ToolpathGeometry::build(const GCodeDoc &doc)
{
    constexpr qsizetype Budget = 1'200'000;
    // Riesige Drucke: verdeckte Fuellung ausduennen, Aussenflaechen bleiben vollstaendig.
    const bool thin = doc.segments.size() > Budget;
    QVector<int> keep;
    keep.reserve(qMin(doc.segments.size(), Budget));
    for (int i = 0; i < doc.segments.size() && keep.size() < Budget * 2; ++i) {
        const auto r = doc.segments[i].role;
        if (!thin || (r != GCodeDoc::Sparse && r != GCodeDoc::InnerWall && r != GCodeDoc::Solid))
            keep << i;
    }
    constexpr int Floats = 10, Verts = 6;
    Buffers b;
    b.vertex.resize(keep.size() * Verts * Floats * qsizetype(sizeof(float)));
    b.index.resize(keep.size() * 12 * qsizetype(sizeof(quint32)));
    auto *f = reinterpret_cast<float *>(b.vertex.data());
    auto *ix = reinterpret_cast<quint32 *>(b.index.data());
    const float total = float(qMax<qsizetype>(1, doc.segments.size()));
    b.lo = QVector3D(1e9f, 1e9f, 1e9f);
    b.hi = -b.lo;
    quint32 base = 0;
    for (int i : std::as_const(keep)) {
        const auto &s = doc.segments[i];
        const auto dir = (s.b - s.a).normalized();
        const QVector3D side(-dir.y(), dir.x(), 0);
        const float hw = s.width / 2;
        for (int end = 0; end < 2; ++end) {
            const auto c = (end ? s.b + dir * hw * .5f : s.a - dir * hw * .5f);
            const QVector3D mid = c - QVector3D(0, 0, s.height * .5f);
            const QVector3D p[3] = {mid + side * hw, c, mid - side * hw};
            const QVector3D n[3] = {(side + QVector3D(0, 0, .25f)).normalized(), {0, 0, 1},
                                    (-side + QVector3D(0, 0, .25f)).normalized()};
            for (int k = 0; k < 3; ++k) {
                *f++ = p[k].x(); *f++ = p[k].y(); *f++ = p[k].z();
                *f++ = n[k].x(); *f++ = n[k].y(); *f++ = n[k].z();
                *f++ = (i + float(end)) / total;
                *f++ = float(s.role);
                *f++ = s.feed / doc.maxFeed;
                *f++ = float(s.slot);
                b.lo = {qMin(b.lo.x(), p[k].x()), qMin(b.lo.y(), p[k].y()), qMin(b.lo.z(), p[k].z())};
                b.hi = {qMax(b.hi.x(), p[k].x()), qMax(b.hi.y(), p[k].y()), qMax(b.hi.z(), p[k].z())};
            }
        }
        for (quint32 k : {0u, 1u, 4u, 0u, 4u, 3u, 1u, 2u, 5u, 1u, 5u, 4u})
            *ix++ = base + k;
        base += Verts;
    }
    return b;
}

void ToolpathGeometry::setBuffers(const Buffers &b)
{
    clear();
    setStride(40);
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 12, Attribute::F32Type);
    addAttribute(Attribute::TexCoord0Semantic, 24, Attribute::F32Type);
    addAttribute(Attribute::TexCoord1Semantic, 32, Attribute::F32Type);
    addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);
    setVertexData(b.vertex);
    setIndexData(b.index);
    setBounds(b.lo, b.hi);
    update();
}

QImage Thumbnail::render(const QVector<Part> &parts, QSize size)
{
    // Kleiner Rasterizer mit Tiefenpuffer: laeuft ohne Fenster und ohne Grafikkarte.
    QMatrix4x4 view;
    view.rotate(-62, 1, 0, 0);
    view.rotate(-35, 0, 0, 1);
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
            const QRgb col = QColor::fromRgbF(p.color.redF() * l, p.color.greenF() * l, p.color.blueF() * l).rgb();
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
