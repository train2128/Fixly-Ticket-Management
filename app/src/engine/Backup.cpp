#include "Backup.h"
#include "Db.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QTimer>

Backup::Backup(Db* db, QString dir, QObject* parent)
    : QObject(parent), m_db(db), m_dir(std::move(dir)), m_timer(new QTimer(this))
{
    QDir().mkpath(m_dir);
    m_timer->setInterval(15 * 60 * 1000);
    connect(m_timer, &QTimer::timeout, this, &Backup::tick);
    m_timer->start();
    QTimer::singleShot(60 * 1000, this, &Backup::tick);
}

void Backup::tick()
{
    const int hours = m_db->setting("backup_interval_hours", "24").toInt();
    if (hours <= 0)
        return;
    const QFileInfoList files = QDir(m_dir).entryInfoList({"fixly-*.db"}, QDir::Files, QDir::Time);
    if (!files.isEmpty() && files.first().lastModified().secsTo(QDateTime::currentDateTime()) < hours * 3600)
        return;
    QString error;
    runNow(&error);
}

bool Backup::runNow(QString* error)
{
    QDir().mkpath(m_dir);
    const QString file = QDir(m_dir).filePath(
        "fixly-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss") + ".db");
    QString err;
    if (!m_db->exec(QString("VACUUM INTO '%1'").arg(QString(file).replace('\'', "''")), {}, &err)) {
        m_lastResult = "Failed: " + err;
        if (error) *error = err;
        return false;
    }
    m_lastResult = "OK";
    prune();
    return true;
}

void Backup::prune()
{
    const int keep = qMax(1, m_db->setting("backup_keep", "14").toInt());
    const QFileInfoList files = QDir(m_dir).entryInfoList({"fixly-*.db"}, QDir::Files, QDir::Time);
    for (int i = keep; i < files.size(); ++i)
        QFile::remove(files[i].absoluteFilePath());
}

QJsonObject Backup::status() const
{
    QJsonArray list;
    for (const QFileInfo& f : QDir(m_dir).entryInfoList({"fixly-*.db"}, QDir::Files, QDir::Time))
        list.append(QJsonObject{{"name", f.fileName()}, {"size", double(f.size())},
                                {"modified", f.lastModified().toUTC().toString(Qt::ISODate)}});
    return QJsonObject{{"dir", m_dir}, {"files", list}, {"last_result", m_lastResult},
                       {"interval_hours", m_db->setting("backup_interval_hours", "24").toInt()},
                       {"keep", m_db->setting("backup_keep", "14").toInt()}};
}
