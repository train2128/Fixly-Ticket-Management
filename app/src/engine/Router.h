#ifndef FIXLY_ROUTER_H
#define FIXLY_ROUTER_H

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrlQuery>
#include <functional>

// The request and answer the engine's routes work with. In the server these
// travel over HTTP; in Fixly - Ticket Management the app calls the routes directly.
struct HttpRequest {
    QString method;
    QString path;
    QUrlQuery query;
    QByteArray body;
    QHash<QString, QString> params;    // from ":name" path segments

    QString param(const QString& name) const { return params.value(name); }
    QString queryValue(const QString& name) const
    {
        return query.queryItemValue(name, QUrl::FullyDecoded);
    }
    QJsonObject json(bool* ok = nullptr) const;
};

struct HttpResponse {
    int status = 200;
    QByteArray contentType = "application/json";
    QByteArray body;

    static HttpResponse json(const QJsonObject& o, int status = 200);
    static HttpResponse json(const QJsonArray& a, int status = 200);
    static HttpResponse error(const QString& message, int status);
    static HttpResponse raw(const QByteArray& data, const QByteArray& type, int status = 200);
};

// Matches "GET /api/v2/tickets/:id" style routes to their handlers.
class Router {
public:
    using Handler = std::function<HttpResponse(HttpRequest&)>;

    void route(const QString& method, const QString& pattern, Handler handler);
    HttpResponse dispatch(HttpRequest& request) const;

private:
    struct Route {
        QString method;
        QStringList segments;
        Handler handler;
    };
    QList<Route> m_routes;
};

#endif
