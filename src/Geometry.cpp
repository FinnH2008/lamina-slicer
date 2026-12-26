#include "Geometry.h"

#include <QtMath>
#include <cstring>

MeshGeometry::MeshGeometry(const Mesh &mesh)
{
    setStride(32);
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 12, Attribute::F32Type);
    addAttribute(Attribute::TexCoord0Semantic, 24, Attribute::F32Type);
    setMesh(mesh);
}

void MeshGeometry::setMesh(const Mesh &mesh, const QVector<quint8> &before)
{
    QByteArray d(mesh.v.size() * 8 * qsizetype(sizeof(float)), Qt::Uninitialized);
    auto *f = reinterpret_cast<float *>(d.data());
    for (qsizetype i = 0; i + 2 < mesh.v.size(); i += 3) {
        const auto n = QVector3D::crossProduct(mesh.v[i + 1] - mesh.v[i], mesh.v[i + 2] - mesh.v[i]).normalized();
        const float now = mesh.paint.value(i / 3), old = before.isEmpty() ? now : before.value(i / 3);
        for (int k = 0; k < 3; ++k) {
            const auto &p = mesh.v[i + k];
            *f++ = p.x(); *f++ = p.y(); *f++ = p.z();
            *f++ = n.x(); *f++ = n.y(); *f++ = n.z();
            *f++ = now; *f++ = old;
        }
    }
    QVector3D lo, hi;
    mesh.bounds(&lo, &hi);
    setVertexData(d);
    setBounds(lo, hi);
    update();
}

ToolpathGeometry::Buffers ToolpathGeometry::build(const GCodeDoc &doc, const QVector<float> &warmth)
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
                *f++ = float(s.role) + .9f * qBound(0.f, warmth.value(s.layer, 0.f), 1.f);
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
