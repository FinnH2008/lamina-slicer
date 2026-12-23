#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

// Profilbibliothek: Drucker, Materialien und Rezepte aus profiles/*.json.
class Library
{
public:
    struct Printer {
        QString id;
        QJsonObject info, machine, process, bases, anchors;
        QJsonArray materials, recipes;
        QHash<QString, int> materialIndex;
        QJsonObject material(const QString &id) const;
        QJsonObject recipe(const QString &id) const;
    };

    bool load(const QString &dir, QString *error);
    const Printer *printer(const QString &id) const;
    const QVector<Printer> &printers() const { return m_printers; }

private:
    QVector<Printer> m_printers;
};
