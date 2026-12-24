#include "Project.h"

#include <QBuffer>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryDir>
#include <private/qzipreader_p.h>
#include <private/qzipwriter_p.h>

bool Project::save(const QString &path, QString *error) const
{
    QTemporaryDir dir;
    QSaveFile file(path);
    if (!dir.isValid() || !file.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("Das Projekt ließ sich nicht speichern: %1").arg(file.errorString());
        return false;
    }
    {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        QZipWriter zip(&buffer);
        zip.addFile("projekt.json", QJsonDocument(state).toJson());
        for (int i = 0; i < meshes.size(); ++i) {
            const QString p = dir.filePath("m.stl");
            QFile f(p);
            if (!meshes[i].writeStl(p, {}, error) || !f.open(QIODevice::ReadOnly))
                return false;
            zip.addFile(QStringLiteral("modell%1.stl").arg(i), f.readAll());
            const auto &paint = meshes[i].paint;
            if (meshes[i].painted())
                zip.addFile(QStringLiteral("farbe%1.bin").arg(i), QByteArray(reinterpret_cast<const char *>(paint.constData()), paint.size()));
        }
        zip.close();
        if (zip.status() != QZipWriter::NoError || file.write(buffer.data()) != buffer.size()) {
            *error = QStringLiteral("Das Projekt ließ sich nicht speichern.");
            return false;
        }
    }
    if (!file.commit()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

bool Project::load(const QString &path, Project *out, QString *error)
{
    *error = QStringLiteral("Diese Projektdatei ist beschädigt.");
    QZipReader zip(path);
    if (!zip.isReadable())
        return false;
    for (const auto &i : zip.fileInfoList())
        if (i.size > 2'000'000'000)
            return false;
    out->state = QJsonDocument::fromJson(zip.fileData("projekt.json")).object();
    if (out->state["format"].toInt() != 1)
        return false;
    QTemporaryDir dir;
    const int n = out->state["meshes"].toInt();
    if (n < 0 || n > 500)
        return false;
    for (int i = 0; i < n; ++i) {
        const QString p = dir.filePath("m.stl");
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly) || f.write(zip.fileData(QStringLiteral("modell%1.stl").arg(i))) <= 0)
            return false;
        f.close();
        auto m = Mesh::load(p, error);
        if (m.size() != 1)
            return false;
        const auto paint = zip.fileData(QStringLiteral("farbe%1.bin").arg(i));
        if (paint.size() == m[0].triangles()) // aeltere Projekte haben keine Bemalung
            m[0].paint = QVector<quint8>(paint.cbegin(), paint.cend());
        out->meshes << m[0];
    }
    error->clear();
    return true;
}
