#include "Importer.h"

#include <QDateTime>
#include <QTimeZone>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QUuid>

namespace {

// 1.x stored two kinds of dates: SQLite's CURRENT_TIMESTAMP ("2026-05-01 10:00:00",
// in UTC) and Qt-bound dates ("2026-05-01T11:00:00", local time).
QString toUtc(const QVariant& v)
{
    const QString s = v.toString().trimmed();
    if (s.isEmpty()) return QString();
    if (s.contains('T')) {
        QDateTime d = QDateTime::fromString(s, Qt::ISODateWithMs);
        if (!d.isValid()) d = QDateTime::fromString(s, Qt::ISODate);
        return d.isValid() ? d.toUTC().toString(Qt::ISODate) : QString();
    }
    QDateTime d = QDateTime::fromString(s.left(19), "yyyy-MM-dd HH:mm:ss");
    if (!d.isValid()) return QString();
    d.setTimeZone(QTimeZone::utc());
    return d.toString(Qt::ISODate);
}

QJsonArray table(QSqlDatabase& db, const QString& sql, const QStringList& dateColumns)
{
    QJsonArray out;
    QSqlQuery q(db);
    if (!q.exec(sql)) return out;
    while (q.next()) {
        QJsonObject o;
        const QSqlRecord rec = q.record();
        for (int i = 0; i < rec.count(); ++i) {
            const QString name = rec.fieldName(i);
            const QVariant v = q.value(i);
            if (dateColumns.contains(name)) o[name] = toUtc(v);
            else if (v.typeId() == QMetaType::LongLong || v.typeId() == QMetaType::Int) o[name] = v.toLongLong();
            else o[name] = v.toString();
        }
        out.append(o);
    }
    return out;
}

bool hasTable(QSqlDatabase& db, const QString& name)
{
    QSqlQuery q(db);
    q.prepare("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name=?");
    q.addBindValue(name);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

} // namespace

namespace Importer {

QString defaultPath()
{
    // 1.x kept its database in the per-user data folder of the "Fixly" app.
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    for (const QString& p : {base + "/Fixly/fixly.db", base + "/Fixly/Fixly/fixly.db"})
        if (QFileInfo::exists(p)) return p;
    return base + "/Fixly/fixly.db";
}

QJsonObject readV1(const QString& path, QString* error, QString* summary)
{
    QJsonObject out;
    if (!QFileInfo::exists(path)) {
        if (error) *error = "That file doesn't exist.";
        return out;
    }
    const QString name = "fixly-import-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
        db.setDatabaseName(path);
        db.setConnectOptions("QSQLITE_OPEN_READONLY");
        if (!db.open()) {
            if (error) *error = db.lastError().text();
        } else if (!hasTable(db, "tickets") || !hasTable(db, "clients")) {
            if (error) *error = "This isn't a Fixly 1.x database.";
        } else {
            out["clients"] = table(db, "SELECT id, name, phone, email, tax_id, notes, created_at FROM clients", {"created_at"});
            out["tickets"] = table(db, "SELECT id, client_id, device_name, status, created_date, due_date, is_picked_up, notes, "
                                       "updated_at, client_name, client_phone, serial_number FROM tickets",
                                   {"created_date", "due_date", "updated_at"});
            out["repairs"] = table(db, "SELECT ticket_id, description, is_completed, completed_date FROM repairs", {"completed_date"});
            if (hasTable(db, "history_log"))
                out["history"] = table(db, "SELECT ticket_id, timestamp, action_type, details FROM history_log", {"timestamp"});
            if (hasTable(db, "accounts"))
                out["accounts"] = table(db, "SELECT username, password_hash, role, display_name, is_active FROM accounts", {});
            if (summary)
                *summary = QString("%1 clients, %2 tickets, %3 repairs, %4 accounts")
                               .arg(out.value("clients").toArray().size()).arg(out.value("tickets").toArray().size())
                               .arg(out.value("repairs").toArray().size()).arg(out.value("accounts").toArray().size());
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return out;
}

} // namespace Importer
