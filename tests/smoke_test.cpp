// Runs a whole repair through the built-in engine, the way the pages do:
// client, ticket, repair lines, stages, a call, a note, a photo, payment,
// pickup, notifications, reports, search and a backup.
// Usage: FIXLY_DATA_DIR=<empty folder> ./fixly-offline-smoke
#include "Api.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QTextStream>

namespace {
Api* api;
int failures = 0;
QTextStream out(stdout);

Reply call(const QString& method, const QString& path, const QJsonObject& body = {}, const QUrlQuery& q = {})
{
    Reply result;
    QEventLoop loop;
    auto done = [&](const Reply& r) { result = r; loop.quit(); };
    if (method == "GET") api->get(path, q, nullptr, done);
    else if (method == "POST") api->post(path, body, nullptr, done);
    else if (method == "PUT") api->put(path, body, nullptr, done);
    else api->del(path, nullptr, done);
    loop.exec();
    return result;
}

void check(bool ok, const QString& what, const Reply& r = {})
{
    out << (ok ? "  ok    " : "  FAIL  ") << what;
    if (!ok) { ++failures; out << "  (" << r.status << " " << r.error() << ")"; }
    out << "\n";
    out.flush();
}
} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("Fixly Offline Smoke");
    api = new Api;
    int events = 0;
    QObject::connect(api, &Api::liveEvent, [&](const QJsonObject&) { ++events; });
    QString error;
    const bool opened = api->open(&error);
    check(opened, "open database " + api->databasePath());

    Reply r = call("GET", "/api/v2/bootstrap");
    check(r.ok() && r.json.value("user").toObject().value("role").toString() == "Admin", "bootstrap: local admin user", r);
    check(r.json.value("stages").toArray().size() >= 5, "bootstrap: default stages", r);
    const QString me = r.json.value("user").toObject().value("id").toString();

    r = call("POST", "/api/v2/tickets", QJsonObject{
        {"client", QJsonObject{{"name", "Test Client"}, {"phone", "20 123 456"}}},
        {"device", QJsonObject{{"category", "phone"}, {"model", "Galaxy A52"}, {"serial", "356000000000001"}}},
        {"problem", "Broken screen"}, {"accessories", QJsonArray{"Case"}},
        {"lines", QJsonArray{QJsonObject{{"description", "Screen replacement"}, {"price", 180}}}},
        {"advance", QJsonObject{{"amount", 50}, {"method", "Cash"}}}});
    check(r.status == 201 && r.json.value("number").toString().startsWith("R-"), "create ticket with client, line and advance", r);
    const QString id = r.json.value("id").toString();
    check(r.json.value("paid").toDouble() == 50 && r.json.value("total").toDouble() == 180, "totals: 180 with 50 paid", r);

    r = call("POST", "/api/v2/tickets/" + id + "/lines", QJsonObject{{"description", "Battery"}, {"price", 40}});
    check(r.ok(), "add a repair line", r);
    r = call("POST", "/api/v2/tickets/" + id + "/status", QJsonObject{{"status", "progress"}, {"note", "Opened it"}});
    check(r.ok() && r.json.value("status").toString() == "progress", "move to In progress with a note", r);
    r = call("POST", "/api/v2/tickets/" + id + "/notes", QJsonObject{{"text", "Ordered the screen"}});
    check(r.ok(), "add a note", r);
    const QByteArray png = QByteArray::fromBase64("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==");
    r = call("POST", "/api/v2/tickets/" + id + "/photos", QJsonObject{{"data", QString::fromLatin1(png.toBase64())}, {"mime", "image/png"}, {"caption", "Before"}});
    check(r.ok(), "add a photo", r);
    r = call("GET", "/api/v2/tickets/" + id);
    const QString photo = r.json.value("photos").toArray().first().toObject().value("id").toString();
    r = call("GET", "/api/v2/photos/" + photo);
    check(r.ok() && r.raw == png, "read the photo back byte for byte", r);
    r = call("POST", "/api/v2/tickets/" + id + "/status", QJsonObject{{"status", "ready"}});
    check(r.ok() && r.json.value("status").toString() == "ready", "move to Repaired", r);

    r = call("GET", "/api/v2/notifications");
    bool callNotice = false;
    for (const QJsonValue& v : r.json.value("items").toArray())
        if (v.toObject().value("ticket_id").toString() == id) callNotice = true;
    check(r.ok() && callNotice, "notification: call the client", r);

    r = call("POST", "/api/v2/tickets/" + id + "/contact", QJsonObject{{"result", "no_answer"}});
    check(r.ok() && !r.json.value("contacted_at").toString().isEmpty(), "record a call: no answer", r);
    r = call("POST", "/api/v2/tickets/" + id + "/payments", QJsonObject{{"amount", 100}, {"method", "Card"}});
    check(r.ok(), "add a payment", r);
    r = call("POST", "/api/v2/tickets/" + id + "/pickup", QJsonObject{{"payment", QJsonObject{{"amount", 70}, {"method", "Cash"}}}});
    check(r.ok() && !r.json.value("closed_at").toString().isEmpty(), "picked up and archived", r);
    check(r.json.value("paid").toDouble() == 220, "fully paid: 220", r);

    r = call("GET", "/api/v2/clients", {}, QUrlQuery("q=20123456"));
    check(r.ok() && r.json.value("items").toArray().size() == 1, "find the client by phone", r);
    r = call("GET", "/api/v2/stats");
    check(r.ok(), "statistics", r);
    r = call("GET", "/api/v2/reports", {}, QUrlQuery("months=6&tz=60"));
    check(r.ok(), "reports", r);
    r = call("PUT", "/api/v2/users/" + me, QJsonObject{{"display_name", "Sami"}});
    check(r.ok() && r.json.value("display_name").toString() == "Sami", "change my name", r);
    r = call("PUT", "/api/v2/settings", QJsonObject{{"shop_name", "Test shop"}});
    check(r.ok(), "save a setting", r);
    r = call("POST", "/api/v2/backups");
    check(r.status == 201 && !r.json.value("files").toArray().isEmpty(), "backup now", r);
    r = call("POST", "/api/v2/auth/login", QJsonObject{{"username", "x"}, {"password", "y"}});
    check(r.status == 404, "no sign-in route offline", r);
    r = call("GET", "/api/v2/posbox/status");
    check(r.status == 404, "no POSBox route offline", r);

    QCoreApplication::processEvents();
    check(events > 5, QString("live change events reached the pages (%1)").arg(events));
    out << (failures ? QString("%1 FAILED\n").arg(failures) : QString("All passed\n"));
    return failures ? 1 : 0;
}
