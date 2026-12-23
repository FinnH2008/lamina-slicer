#include "Library.h"

#include <QFile>
#include <QJsonDocument>

static QJsonDocument readJson(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("%1 fehlt").arg(path);
        return {};
    }
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError)
        *error = QStringLiteral("%1: %2").arg(path, pe.errorString());
    return doc;
}

bool Library::load(const QString &dir, QString *error)
{
    error->clear();
    m_printers.clear();
    const auto index = readJson(dir + "/index.json", error).object();
    for (const auto &v : index["printers"].toArray()) {
        Printer p;
        p.info = v.toObject();
        p.id = p.info["id"].toString();
        const QString base = dir + "/" + p.id;
        p.machine = readJson(base + ".machine.json", error).object();
        p.process = readJson(base + ".process.json", error).object();
        p.bases = readJson(base + ".bases.json", error).object();
        p.materials = readJson(base + ".materials.json", error).array();
        const auto r = readJson(base + ".recipes.json", error).object();
        p.anchors = r["anchors"].toObject();
        p.recipes = r["recipes"].toArray();
        for (int i = 0; i < p.materials.size(); ++i)
            p.materialIndex.insert(p.materials[i].toObject()["id"].toString(), i);
        m_printers.append(p);
    }
    return error->isEmpty() && !m_printers.isEmpty();
}

const Library::Printer *Library::printer(const QString &id) const
{
    for (const auto &p : m_printers)
        if (p.id == id)
            return &p;
    return nullptr;
}

QJsonObject Library::Printer::material(const QString &id) const
{
    const auto it = materialIndex.find(id);
    return it == materialIndex.end() ? QJsonObject() : materials[*it].toObject();
}

QJsonObject Library::Printer::recipe(const QString &id) const
{
    for (const auto &r : recipes)
        if (r.toObject()["id"] == id)
            return r.toObject();
    return {};
}
