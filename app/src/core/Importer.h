#ifndef FIXLY_IMPORTER_H
#define FIXLY_IMPORTER_H

#include <QJsonObject>
#include <QString>

// Reads a Fixly 1.x database (fixly.db) into the JSON the server's
// /api/v2/import expects. Nothing in the old file is changed.
namespace Importer {
QString defaultPath();
QJsonObject readV1(const QString& path, QString* error, QString* summary);
}

#endif
