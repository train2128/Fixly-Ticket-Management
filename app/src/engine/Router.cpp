#include "Router.h"

#include <QJsonDocument>
#include <QJsonParseError>

QJsonObject HttpRequest::json(bool* ok) const
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
    const bool good = err.error == QJsonParseError::NoError && doc.isObject();
    if (ok) *ok = good || body.trimmed().isEmpty();
    return good ? doc.object() : QJsonObject();
}

HttpResponse HttpResponse::json(const QJsonObject& o, int status)
{
    HttpResponse r;
    r.status = status;
    r.body = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return r;
}

HttpResponse HttpResponse::json(const QJsonArray& a, int status)
{
    HttpResponse r;
    r.status = status;
    r.body = QJsonDocument(a).toJson(QJsonDocument::Compact);
    return r;
}

HttpResponse HttpResponse::error(const QString& message, int status)
{
    return json(QJsonObject{{"error", message}}, status);
}

HttpResponse HttpResponse::raw(const QByteArray& data, const QByteArray& type, int status)
{
    HttpResponse r;
    r.status = status;
    r.contentType = type;
    r.body = data;
    return r;
}

void Router::route(const QString& method, const QString& pattern, Handler handler)
{
    m_routes.append({method, pattern.split('/', Qt::SkipEmptyParts), std::move(handler)});
}

HttpResponse Router::dispatch(HttpRequest& req) const
{
    const QStringList parts = req.path.split('/', Qt::SkipEmptyParts);
    bool pathMatched = false;
    for (const Route& r : m_routes) {
        if (r.segments.size() != parts.size())
            continue;
        QHash<QString, QString> params;
        bool ok = true;
        for (int i = 0; i < parts.size() && ok; ++i) {
            if (r.segments[i].startsWith(':'))
                params.insert(r.segments[i].mid(1), parts[i]);
            else
                ok = r.segments[i] == parts[i];
        }
        if (!ok) continue;
        pathMatched = true;
        if (r.method != req.method) continue;
        req.params = params;
        return r.handler(req);
    }
    return pathMatched ? HttpResponse::error("Method not allowed", 405)
                       : HttpResponse::error("Not found", 404);
}
