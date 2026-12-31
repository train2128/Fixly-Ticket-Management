#include "Api.h"

#include "Backup.h"
#include "Db.h"
#include "Engine.h"
#include "Router.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>

QString Reply::error() const
{
    const QString e = json.value("error").toString();
    return e.isEmpty() ? QStringLiteral("Something went wrong (%1).").arg(status) : e;
}

Api::Api(QObject* parent) : QObject(parent), m_db(new Db), m_router(new Router) {}

Api::~Api() = default;

QString Api::dataDir()
{
    // FIXLY_DATA_DIR lets you keep the database somewhere else (a USB stick, a synced folder).
    const QString custom = qEnvironmentVariable("FIXLY_DATA_DIR");
    if (!custom.isEmpty()) return custom;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // 1.0.0 was first published as "Fixly Offline": move its folder over once.
    const QString old = QDir::cleanPath(dir + "/../Fixly Offline");
    if (!QDir(dir).exists() && QDir(old).exists())
        QDir().rename(old, dir);
    return dir;
}

QString Api::databasePath() const { return m_db->path(); }

QString Api::backupDir() const { return m_backup ? m_backup->dir() : QString(); }

bool Api::open(QString* error)
{
    const QString dir = dataDir();
    if (!QDir().mkpath(dir)) {
        if (error) *error = QString("Can't create the data folder %1").arg(dir);
        return false;
    }
    const QString path = QDir(dir).filePath("fixly.db");
    if (!m_db->open(path, error))
        return false;
    QString name = qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME"));
    if (!m_db->migrate(name, QString(), error, nullptr))
        return false;

    m_backup = new Backup(m_db.get(), QDir(dir).filePath("backups"), this);
    m_engine = new Engine(m_db.get(), m_backup, this);
    m_engine->setPublisher([this](const QString& entity, const QString& id, const QString& actor, const QString& summary) {
        const QJsonObject ev{{"type", "change"}, {"entity", entity}, {"id", id}, {"actor", actor},
                             {"summary", summary}, {"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
        // After the answer that caused it, like the server's live feed.
        QTimer::singleShot(0, this, [this, ev]() { emit liveEvent(ev); });
    });
    m_engine->registerRoutes(*m_router);
    return true;
}

void Api::send(const QString& method, const QString& path, const QUrlQuery& query, const QByteArray& body,
               QObject* context, Callback done)
{
    QPointer<QObject> guard(context);
    const bool hasContext = context != nullptr;
    // Answer on the next turn of the event loop, as a network reply would.
    QTimer::singleShot(0, this, [=]() {
        if (hasContext && !guard) return;
        Reply r;
        if (!m_engine) {
            r.status = 503;
            r.json = QJsonObject{{"error", "The local database is not open."}};
        } else {
            HttpRequest req;
            req.method = method;
            req.path = path;
            req.query = query;
            req.body = body;
            const HttpResponse res = m_router->dispatch(req);
            r.status = res.status;
            r.raw = res.body;
            const QJsonDocument doc = QJsonDocument::fromJson(res.body);
            if (doc.isObject()) r.json = doc.object();
        }
        if (hasContext && !guard) return;
        if (done) done(r);
    });
}

void Api::get(const QString& path, const QUrlQuery& query, QObject* context, Callback done)
{
    send("GET", path, query, {}, context, std::move(done));
}

void Api::post(const QString& path, const QJsonObject& body, QObject* context, Callback done)
{
    send("POST", path, {}, QJsonDocument(body).toJson(QJsonDocument::Compact), context, std::move(done));
}

void Api::put(const QString& path, const QJsonObject& body, QObject* context, Callback done)
{
    send("PUT", path, {}, QJsonDocument(body).toJson(QJsonDocument::Compact), context, std::move(done));
}

void Api::del(const QString& path, QObject* context, Callback done)
{
    send("DELETE", path, {}, {}, context, std::move(done));
}
