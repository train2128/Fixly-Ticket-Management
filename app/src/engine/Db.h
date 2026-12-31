#ifndef FIXLY_DB_H
#define FIXLY_DB_H

#include <QJsonArray>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QString>
#include <QVariantList>
#include <functional>

// The one SQLite connection of the server and small query helpers.
// The server is single-threaded, so this connection is never shared
// between threads.
class Db {
public:
    bool open(const QString& path, QString* error);
    bool migrate(const QString& adminUser, const QString& adminPass, QString* error, QString* notice);

    QSqlDatabase& handle() { return m_db; }
    QString path() const { return m_path; }

    bool exec(const QString& sql, const QVariantList& binds = {}, QString* error = nullptr);
    QJsonArray rows(const QString& sql, const QVariantList& binds = {});
    QJsonObject row(const QString& sql, const QVariantList& binds = {}, bool* found = nullptr);
    QVariant value(const QString& sql, const QVariantList& binds = {}, const QVariant& fallback = {});

    bool begin() { return m_db.transaction(); }
    bool commit() { return m_db.commit(); }
    void rollback() { m_db.rollback(); }

    QString setting(const QString& key, const QString& fallback = {});
    void setSetting(const QString& key, const QString& value);
    QJsonObject settings();

    // R-1043 style numbers, never reused.
    QString nextTicketNumber();

    void history(const QString& ticketId, const QString& actor, const QString& action, const QString& details,
                 const QString& note = QString());

    static QString now();        // UTC, ISO 8601 with Z
    static QString newId();
    static QString normalizeDate(const QString& iso);   // "" stays ""
    static QString digits(const QString& s);
    static QString phoneKey(const QString& s);

private:
    bool createSchema(QString* error);
    void seedDefaults();
    bool upgradeLegacy(QString* error);
    void upgradeColumns();
    void runOnce(const QString& flag, const std::function<void()>& change);

    QSqlDatabase m_db;
    QString m_path;
};

#endif
