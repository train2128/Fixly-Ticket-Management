#ifndef FIXLY_BACKUP_H
#define FIXLY_BACKUP_H

#include <QJsonObject>
#include <QObject>
#include <QString>

class Db;
class QTimer;

// Automatic backups: a consistent copy of the database (VACUUM INTO) every
// few hours into the backup folder, keeping the newest N copies.
// Restore = stop the container and copy a backup over fixly-server.db.
class Backup : public QObject {
    Q_OBJECT
public:
    Backup(Db* db, QString dir, QObject* parent = nullptr);

    bool runNow(QString* error);
    QJsonObject status() const;
    QString dir() const { return m_dir; }

private:
    void tick();
    void prune();

    Db* m_db;
    QString m_dir;
    QTimer* m_timer;
    QString m_lastResult;
};

#endif
