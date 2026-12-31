#ifndef FIXLY_API_H
#define FIXLY_API_H

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QUrlQuery>
#include <functional>
#include <memory>

class Backup;
class Db;
class Engine;
class Router;

struct Reply {
    int status = 0;
    QJsonObject json;
    QByteArray raw;
    bool ok() const { return status >= 200 && status < 300; }
    QString error() const;
};

// Everything the pages ask for. Fixly Offline answers on this computer: the
// same routes as fixly-server, run in-process on a local SQLite file.
// Callbacks still run later on the main thread, and only while `context` is
// alive, so the pages work exactly as they did with the server.
class Api : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(const Reply&)>;

    explicit Api(QObject* parent = nullptr);
    ~Api() override;

    // Opens (or creates) the database. Call once at start-up.
    bool open(QString* error);
    QString databasePath() const;
    QString backupDir() const;
    static QString dataDir();

    bool online() const { return true; }
    QString via() const { return QStringLiteral("This computer"); }

    void get(const QString& path, const QUrlQuery& query, QObject* context, Callback done);
    void post(const QString& path, const QJsonObject& body, QObject* context, Callback done);
    void put(const QString& path, const QJsonObject& body, QObject* context, Callback done);
    void del(const QString& path, QObject* context, Callback done);

    void startLive() {}
    void stopLive() {}

signals:
    void onlineChanged(bool online);   // never emitted offline; kept for the pages
    void reconnected();
    void liveEvent(const QJsonObject& event);

private:
    void send(const QString& method, const QString& path, const QUrlQuery& query, const QByteArray& body,
              QObject* context, Callback done);

    std::unique_ptr<Db> m_db;
    Backup* m_backup = nullptr;
    Engine* m_engine = nullptr;
    std::unique_ptr<Router> m_router;
};

#endif
