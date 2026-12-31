#ifndef FIXLY_ENGINE_H
#define FIXLY_ENGINE_H

#include "Router.h"

#include <QObject>
#include <functional>

class Backup;
class Db;

struct AuthUser {
    bool valid = false;
    QString id;
    QString username;
    QString role;
    QString displayName;
    bool isAdmin() const { return role == "Admin"; }
    QString name() const { return displayName.isEmpty() ? username : displayName; }
};

// Every /api/v2 route of fixly-server, running inside the app on a local
// SQLite file. There is no network, no sign-in and no POSBox link.
class Engine : public QObject {
    Q_OBJECT
public:
    using Publish = std::function<void(const QString& entity, const QString& id, const QString& actor, const QString& summary)>;

    Engine(Db* db, Backup* backup, QObject* parent = nullptr);
    void setPublisher(Publish p) { m_publish = std::move(p); }
    // Closes a ticket as picked up; returns an error or "".
    QString closeTicket(const QString& id, const QJsonObject& body, const QString& actor, const QString& username = QString());

    void registerRoutes(Router& http);

private:
    enum class Access { User, Admin };
    using Fn = std::function<HttpResponse(HttpRequest&, const AuthUser&)>;

    void on(Router& http, const QString& method, const QString& path, Access access, Fn fn);
    AuthUser localUser();

    void authRoutes(Router& http);
    void ticketRoutes(Router& http);
    void clientRoutes(Router& http);
    void deviceRoutes(Router& http);
    void settingsRoutes(Router& http);
    void reportRoutes(Router& http);
    void noticeRoutes(Router& http);
    void importRoutes(Router& http);

    QJsonObject ticketFull(const QString& id, bool* found = nullptr);
    QJsonObject ticketSummary(const QString& id);
    QJsonObject stage(const QString& key);
    QString firstQueueStage();
    QString resolveClient(const QJsonObject& client, const AuthUser& user, QString* name, QString* phone, QString* error);
    QString resolveDevice(const QJsonObject& device, const QString& clientId);
    QString money(double v);
    void changed(const QString& entity, const QString& id, const AuthUser& user, const QString& summary = {});

    Db* m_db;
    Backup* m_backup;
    Publish m_publish;
};

#endif
