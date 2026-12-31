#include "Engine.h"
#include "Backup.h"
#include "Db.h"

#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QSet>

namespace {


const char* kTicketSummary =
    "SELECT t.id, t.number, t.status, t.category, t.model, t.serial, t.problem, t.client_id, "
    "t.client_name, t.client_phone, t.technician, t.received_at, t.due_at, t.closed_at, t.version, "
    "t.updated_at, t.device_id, t.warranty_days, "
    "(SELECT COALESCE(SUM(price), 0) FROM lines l WHERE l.ticket_id = t.id) AS total, "
    "(SELECT COALESCE(SUM(amount), 0) FROM payments p WHERE p.ticket_id = t.id) AS paid, "
    "(SELECT COUNT(*) FROM lines l WHERE l.ticket_id = t.id) AS line_count, "
    "(SELECT COUNT(*) FROM lines l WHERE l.ticket_id = t.id AND l.done = 1) AS lines_done, "
    "t.contact_status, t.contacted_at, t.pickup_at, t.call_again_at, "
    "COALESCE((SELECT MAX(h.at) FROM history h WHERE h.ticket_id = t.id AND h.action = 'status'), t.received_at) AS stage_since, "
    "'' AS posbox_state, '' AS posbox_number "
    "FROM tickets t ";

QString str(const QJsonObject& o, const char* key) { return o.value(key).toString().trimmed(); }

bool has(const QJsonObject& o, const char* key) { return o.contains(key); }

QString slug(const QString& name)
{
    QString s = name.toLower();
    s.replace(QRegularExpression("[^a-z0-9]+"), "_");
    s = s.left(24);
    while (s.startsWith('_')) s.remove(0, 1);
    while (s.endsWith('_')) s.chop(1);
    return s.isEmpty() ? QString("item") : s;
}

QString joinAccessories(const QJsonValue& v)
{
    if (v.isArray())
        return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    if (v.isString() && !v.toString().isEmpty())
        return QString::fromUtf8(QJsonDocument(QJsonArray{v.toString()}).toJson(QJsonDocument::Compact));
    return "[]";
}

QJsonArray parseAccessories(const QString& s)
{
    const QJsonDocument d = QJsonDocument::fromJson(s.toUtf8());
    return d.isArray() ? d.array() : QJsonArray();
}

QString accessoriesText(const QString& s)
{
    QStringList out;
    for (const QJsonValue& v : parseAccessories(s)) out << v.toString();
    return out.isEmpty() ? QString("nothing") : out.join(", ");
}

const QStringList& roles()
{
    static const QStringList r{"Admin", "Receptionist", "Technician"};
    return r;
}

const QStringList& tones()
{
    static const QStringList t{"neutral", "blue", "green", "red", "amber", "purple", "teal"};
    return t;
}

const QStringList& kinds()
{
    static const QStringList k{"queue", "active", "waiting", "ready", "cancelled"};
    return k;
}

} // namespace

Engine::Engine(Db* db, Backup* backup, QObject* parent)
    : QObject(parent), m_db(db), m_backup(backup)
{
}

QString Engine::money(double v)
{
    return QString::number(v, 'f', m_db->setting("currency_decimals", "3").toInt()) + ' ' +
           m_db->setting("currency", "TND");
}

void Engine::changed(const QString& entity, const QString& id, const AuthUser& user, const QString& summary)
{
    if (m_publish)
        m_publish(entity, id, user.name(), summary);
}

// Offline: one person uses this computer. They are the shop's first active
// administrator, created on first start.
AuthUser Engine::localUser()
{
    AuthUser u;
    bool found = false;
    const QJsonObject r = m_db->row(
        "SELECT id, username, role, display_name FROM users WHERE is_active = 1 "
        "ORDER BY role = 'Admin' DESC, created_at LIMIT 1", {}, &found);
    if (!found) return u;
    u.valid = true;
    u.id = r.value("id").toString();
    u.username = r.value("username").toString();
    u.role = "Admin";
    u.displayName = r.value("display_name").toString();
    return u;
}

void Engine::on(Router& http, const QString& method, const QString& path, Access access, Fn fn)
{
    http.route(method, path, [this, access, fn](HttpRequest& req) {
        const AuthUser user = localUser();
        if (!user.valid)
            return HttpResponse::error("The local database has no user", 500);
        if (access == Access::Admin && !user.isAdmin())
            return HttpResponse::error("Only an administrator can do this", 403);
        bool ok = true;
        req.json(&ok);
        if (!ok)
            return HttpResponse::error("Invalid JSON body", 400);
        return fn(req, user);
    });
}

void Engine::registerRoutes(Router& http)
{
    http.route("GET", "/healthz", [this](HttpRequest&) {
        return HttpResponse::json(QJsonObject{{"status", "ok"}, {"service", "fixly-ticket-management"},
                                              {"version", FIXLY_VERSION}, {"api", 2}, {"time", Db::now()}});
    });
    authRoutes(http);
    ticketRoutes(http);
    clientRoutes(http);
    deviceRoutes(http);
    settingsRoutes(http);
    reportRoutes(http);
    noticeRoutes(http);
    importRoutes(http);
}

// ---------------------------------------------------------------------------
// Auth
// ---------------------------------------------------------------------------

void Engine::authRoutes(Router& http)
{
    on(http, "GET", "/api/v2/bootstrap", Access::User, [this](HttpRequest&, const AuthUser& user) {
        QJsonObject out;
        out["user"] = QJsonObject{{"id", user.id}, {"username", user.username}, {"role", user.role},
                                  {"display_name", user.displayName}};
        out["users"] = m_db->rows("SELECT id, username, display_name, role, is_active FROM users ORDER BY display_name, username");
        out["stages"] = m_db->rows("SELECT * FROM stages ORDER BY position");
        out["categories"] = m_db->rows("SELECT * FROM categories ORDER BY position");
        out["templates"] = m_db->rows("SELECT * FROM templates ORDER BY position, name");
        out["settings"] = m_db->settings();
        out["server"] = QJsonObject{{"version", FIXLY_VERSION}, {"offline", true}};
        out["posbox"] = QJsonObject{{"enabled", false}};
        return HttpResponse::json(out);
    });
}

// ---------------------------------------------------------------------------
// Tickets
// ---------------------------------------------------------------------------

QJsonObject Engine::stage(const QString& key)
{
    return m_db->row("SELECT * FROM stages WHERE key = ?", {key});
}

QString Engine::firstQueueStage()
{
    QString k = m_db->value("SELECT key FROM stages WHERE kind = 'queue' ORDER BY position LIMIT 1").toString();
    if (k.isEmpty())
        k = m_db->value("SELECT key FROM stages ORDER BY position LIMIT 1").toString();
    return k;
}

QJsonObject Engine::ticketSummary(const QString& id)
{
    return m_db->row(QString(kTicketSummary) + "WHERE t.id = ?", {id});
}

QString Engine::closeTicket(const QString& id, const QJsonObject& body, const QString& actor, const QString& username)
{
    bool found = false;
    const QJsonObject cur = m_db->row("SELECT * FROM tickets WHERE id = ? AND deleted_at = ''", {id}, &found);
    if (!found) return "Ticket not found";
    if (!cur.value("closed_at").toString().isEmpty()) return "This device was already picked up";
    m_db->begin();
    const QJsonObject pay = body.value("payment").toObject();
    if (pay.value("amount").toDouble() > 0) {
        const QString method = str(pay, "method").isEmpty() ? QString("Cash") : str(pay, "method");
        m_db->exec("INSERT INTO payments (id, ticket_id, amount, method, note, created_by, created_at) VALUES (?, ?, ?, ?, 'At pickup', ?, ?)",
                   {Db::newId(), id, pay.value("amount").toDouble(), method, actor, Db::now()});
        m_db->history(id, actor, "payment", QString("Paid at pickup: %1 (%2)").arg(money(pay.value("amount").toDouble()), method));
    }
    const bool unrepaired = stage(cur.value("status").toString()).value("kind").toString() == "cancelled";
    if (body.value("free").toBool()) {
        // Handed back without charging: a "No charge" line clears what was left to pay.
        const double total = m_db->value("SELECT COALESCE(SUM(price), 0) FROM lines WHERE ticket_id = ?", {id}).toDouble();
        const double paid = m_db->value("SELECT COALESCE(SUM(amount), 0) FROM payments WHERE ticket_id = ?", {id}).toDouble();
        const double left = total - paid;
        if (left > 0.0005) {
            const int pos = m_db->value("SELECT COALESCE(MAX(position), 0) + 1 FROM lines WHERE ticket_id = ?", {id}).toInt();
            m_db->exec("INSERT INTO lines (id, ticket_id, description, price, done, done_by, done_at, position, created_at) "
                       "VALUES (?, ?, ?, ?, 1, ?, ?, ?, ?)",
                       {Db::newId(), id, unrepaired ? QString("No charge (returned unrepaired)") : QString("No charge"), -left, actor,
                        Db::now(), pos, Db::now()});
            m_db->history(id, actor, "payment", QString("Nothing charged: %1 waived").arg(money(left)));
        }
    }
    m_db->exec("UPDATE tickets SET closed_at = ?, version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), Db::now(), id});
    m_db->history(id, actor, "pickup", unrepaired ? QString("Returned to the client unrepaired") : QString("Picked up by the client"),
                  str(body, "note"));

    // In the bell on every computer.
    const double total = m_db->value("SELECT COALESCE(SUM(price), 0) FROM lines WHERE ticket_id = ?", {id}).toDouble();
    const double paid = m_db->value("SELECT COALESCE(SUM(amount), 0) FROM payments WHERE ticket_id = ?", {id}).toDouble();
    const double now = pay.value("amount").toDouble();
    QString money_;
    if (body.value("free").toBool() || total < 0.0005) money_ = "No charge";
    else if (total - paid > 0.0005) money_ = QString("%1 unpaid").arg(money(total - paid));
    else if (now > 0.0005) money_ = QString("Paid %1").arg(money(now));
    else money_ = "Paid before";
    QString model = cur.value("model").toString().trimmed();
    if (model.isEmpty()) model = m_db->value("SELECT name FROM categories WHERE key = ?", {cur.value("category").toString()}).toString();
    m_db->exec("INSERT INTO notice_log (kind, ticket_id, title, subtitle, created_at) VALUES ('picked_up', ?, ?, ?, ?)",
               {id, QString("%1 picked up%2").arg(cur.value("number").toString(), unrepaired ? QString(" (unrepaired)") : QString()),
                QString("%1 · %2 · %3 · by %4").arg(model, cur.value("client_name").toString(), money_, actor), Db::now()});
    Q_UNUSED(username)   // the computer that did it hides its own pop-up (several PCs can share one account)
    m_db->commit();
    return QString();
}

QJsonObject Engine::ticketFull(const QString& id, bool* found)
{
    bool f = false;
    QJsonObject t = m_db->row(
        "SELECT t.*, "
        "(SELECT COALESCE(SUM(price), 0) FROM lines l WHERE l.ticket_id = t.id) AS total, "
        "(SELECT COALESCE(SUM(amount), 0) FROM payments p WHERE p.ticket_id = t.id) AS paid "
        "FROM tickets t WHERE t.id = ? AND t.deleted_at = ''",
        {id}, &f);
    if (found) *found = f;
    if (!f) return t;
    t["accessories"] = parseAccessories(t.value("accessories").toString());
    t["lines"] = m_db->rows("SELECT * FROM lines WHERE ticket_id = ? ORDER BY position, created_at", {id});
    t["payments"] = m_db->rows("SELECT * FROM payments WHERE ticket_id = ? ORDER BY created_at", {id});
    t["history"] = m_db->rows("SELECT * FROM history WHERE ticket_id = ? ORDER BY id DESC", {id});
    t["photos"] = m_db->rows("SELECT id, caption, created_by, created_at FROM photos WHERE ticket_id = ? ORDER BY created_at", {id});
    const QString clientId = t.value("client_id").toString();
    t["client_visits"] = clientId.isEmpty() ? 0
        : m_db->value("SELECT COUNT(*) FROM tickets WHERE client_id = ? AND deleted_at = ''", {clientId}).toInt();
    return t;
}

// Finds or creates the client. Returns its id ("" for a walk-in).
QString Engine::resolveClient(const QJsonObject& c, const AuthUser& user, QString* name, QString* phone, QString* error)
{
    Q_UNUSED(user);
    const QString id = str(c, "id");
    if (!id.isEmpty()) {
        bool found = false;
        const QJsonObject row = m_db->row("SELECT * FROM clients WHERE id = ? AND deleted_at = ''", {id}, &found);
        if (!found) {
            if (error) *error = "That client no longer exists";
            return QString();
        }
        *name = row.value("name").toString();
        *phone = row.value("phone").toString();
        return id;
    }
    *name = str(c, "name");
    *phone = str(c, "phone");
    const QString digits = Db::phoneKey(*phone);
    if (digits.isEmpty() && m_db->setting("require_phone", "1") == "1") {
        if (error) *error = "A phone number is required (you can turn this off in Settings)";
        return QString();
    }
    if (digits.isEmpty() && name->isEmpty()) {
        *name = "Walk-in";
        return QString();
    }
    if (!digits.isEmpty()) {
        const QString existing = m_db->value(
            "SELECT id FROM clients WHERE phone_digits = ? AND deleted_at = '' ORDER BY created_at LIMIT 1", {digits}).toString();
        if (!existing.isEmpty()) {
            if (!name->isEmpty())
                m_db->exec("UPDATE clients SET name = ?, updated_at = ? WHERE id = ? AND name = ''", {*name, Db::now(), existing});
            else
                *name = m_db->value("SELECT name FROM clients WHERE id = ?", {existing}).toString();
            return existing;
        }
    }
    if (name->isEmpty()) *name = "Walk-in";
    const QString newId = Db::newId();
    m_db->exec("INSERT INTO clients (id, name, phone, phone_digits, email, tax_id, notes, created_at, updated_at) "
               "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
               {newId, *name, *phone, digits, str(c, "email"), str(c, "tax_id"), str(c, "notes"), Db::now(), Db::now()});
    return newId;
}

QString Engine::resolveDevice(const QJsonObject& d, const QString& clientId)
{
    const QString id = str(d, "id");
    const QString category = str(d, "category").isEmpty() ? QString("other") : str(d, "category");
    const QString model = str(d, "model");
    const QString serial = str(d, "serial");
    if (!id.isEmpty() && !m_db->value("SELECT id FROM devices WHERE id = ?", {id}).toString().isEmpty()) {
        m_db->exec("UPDATE devices SET category = ?, model = ?, serial = ?, client_id = CASE WHEN ? = '' THEN client_id ELSE ? END, "
                   "updated_at = ? WHERE id = ?",
                   {category, model, serial, clientId, clientId, Db::now(), id});
        return id;
    }
    if (!serial.isEmpty()) {
        const QString existing = m_db->value("SELECT id FROM devices WHERE serial = ? COLLATE NOCASE ORDER BY created_at LIMIT 1",
                                             {serial}).toString();
        if (!existing.isEmpty()) {
            m_db->exec("UPDATE devices SET category = ?, model = CASE WHEN ? = '' THEN model ELSE ? END, "
                       "client_id = CASE WHEN ? = '' THEN client_id ELSE ? END, updated_at = ? WHERE id = ?",
                       {category, model, model, clientId, clientId, Db::now(), existing});
            return existing;
        }
    }
    if (model.isEmpty() && serial.isEmpty() && clientId.isEmpty())
        return QString();
    const QString newId = Db::newId();
    m_db->exec("INSERT INTO devices (id, client_id, category, model, serial, notes, created_at, updated_at) VALUES (?, ?, ?, ?, ?, '', ?, ?)",
               {newId, clientId, category, model, serial, Db::now(), Db::now()});
    return newId;
}

void Engine::ticketRoutes(Router& http)
{
    on(http, "GET", "/api/v2/tickets", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString view = req.queryValue("view").isEmpty() ? QString("open") : req.queryValue("view");
        const QString q = req.queryValue("q").trimmed();
        QString where = "WHERE t.deleted_at = '' ";
        QVariantList binds;
        QString order = "ORDER BY t.received_at DESC";
        if (view == "open") {
            where += "AND t.closed_at = '' ";
        } else if (view == "today") {
            const QString a = Db::normalizeDate(req.queryValue("day_start"));
            const QString b = Db::normalizeDate(req.queryValue("day_end"));
            where += "AND ((t.received_at >= ? AND t.received_at < ?) OR (t.closed_at >= ? AND t.closed_at < ?) "
                     "OR (t.closed_at = '' AND t.due_at >= ? AND t.due_at < ?)) ";
            binds << a << b << a << b << a << b;
        } else if (view == "mine") {
            where += "AND t.closed_at = '' AND t.technician = ? ";
            binds << user.username;
        } else if (view == "closed" || view == "archive") {
            where += "AND t.closed_at <> '' ";
            order = "ORDER BY t.closed_at DESC";
        } else if (view == "pickup") {
            // Repaired or unrepairable, waiting for the client.
            where += "AND t.closed_at = '' AND t.status IN (SELECT key FROM stages WHERE kind IN ('ready', 'cancelled')) ";
            order = "ORDER BY t.updated_at DESC";
        } else if (view == "repair") {
            where += "AND t.closed_at = '' AND t.status NOT IN (SELECT key FROM stages WHERE kind IN ('ready', 'cancelled')) ";
        }
        if (user.role == "Technician" && m_db->setting("tech_own_only") == "1") {
            where += "AND (t.technician = ? OR t.technician = '') ";
            binds << user.username;
        }
        if (!q.isEmpty()) {
            const QString like = '%' + q + '%';
            const QString digits = Db::phoneKey(q);
            where += "AND (t.number LIKE ? OR t.model LIKE ? OR t.serial LIKE ? OR t.client_name LIKE ? "
                     "OR t.problem LIKE ? OR t.client_phone LIKE ? ";
            binds << like << like << like << like << like << like;
            if (digits.size() >= 3) {
                where += "OR REPLACE(REPLACE(REPLACE(t.client_phone, ' ', ''), '+', ''), '-', '') LIKE ? ";
                binds << '%' + digits + '%';
            }
            where += ") ";
        }
        const int limit = qBound(1, req.queryValue("limit").isEmpty() ? 500 : req.queryValue("limit").toInt(), 2000);
        return HttpResponse::json(QJsonObject{
            {"items", m_db->rows(QString(kTicketSummary) + where + order + QString(" LIMIT %1").arg(limit), binds)}});
    });

    on(http, "GET", "/api/v2/tickets/:id", Access::User, [this](HttpRequest& req, const AuthUser&) {
        bool found = false;
        const QJsonObject t = ticketFull(req.param("id"), &found);
        return found ? HttpResponse::json(t) : HttpResponse::error("Ticket not found", 404);
    });

    on(http, "POST", "/api/v2/tickets", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject body = req.json();
        m_db->begin();
        QString clientName, clientPhone, error;
        const QString clientId = resolveClient(body.value("client").toObject(), user, &clientName, &clientPhone, &error);
        if (!error.isEmpty()) {
            m_db->rollback();
            return HttpResponse::error(error, 400);
        }
        const QJsonObject device = body.value("device").toObject();
        const QString deviceId = resolveDevice(device, clientId);
        QString status = str(body, "status");
        if (status.isEmpty() || stage(status).isEmpty())
            status = firstQueueStage();
        const QString id = Db::newId();
        const QString number = m_db->nextTicketNumber();
        const int warranty = has(body, "warranty_days") ? body.value("warranty_days").toInt()
                                                        : m_db->setting("warranty_days", "90").toInt();
        const QString now = Db::now();
        if (!m_db->exec("INSERT INTO tickets (id, number, client_id, device_id, client_name, client_phone, category, model, serial, "
                        "problem, condition, accessories, unlock_code, notes, status, technician, received_by, received_at, "
                        "due_at, warranty_days, version, updated_at) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1, ?)",
                        {id, number, clientId, deviceId, clientName, clientPhone,
                         str(device, "category").isEmpty() ? QString("other") : str(device, "category"),
                         str(device, "model"), str(device, "serial"), str(body, "problem"), str(body, "condition"),
                         joinAccessories(body.value("accessories")), str(body, "unlock_code"), str(body, "notes"),
                         status, str(body, "technician"), user.name(), now, Db::normalizeDate(str(body, "due_at")),
                         warranty, now}, &error)) {
            m_db->rollback();
            return HttpResponse::error("Could not create the ticket: " + error, 500);
        }
        int pos = 0;
        for (const QJsonValue& v : body.value("lines").toArray()) {
            const QJsonObject l = v.toObject();
            if (str(l, "description").isEmpty()) continue;
            m_db->exec("INSERT INTO lines (id, ticket_id, description, price, done, position, created_at) VALUES (?, ?, ?, ?, 0, ?, ?)",
                       {Db::newId(), id, str(l, "description"), l.value("price").toDouble(), pos++, now});
        }
        const QString model = str(device, "model").isEmpty() ? QString("device") : str(device, "model");
        m_db->history(id, user.name(), "received",
                      QString("Received %1 from %2. Left with it: %3").arg(model, clientName,
                                                                         accessoriesText(joinAccessories(body.value("accessories")))));
        const QJsonObject adv = body.value("advance").toObject();
        if (adv.value("amount").toDouble() > 0) {
            const QString method = str(adv, "method").isEmpty() ? QString("Cash") : str(adv, "method");
            m_db->exec("INSERT INTO payments (id, ticket_id, amount, method, note, created_by, created_at) VALUES (?, ?, ?, ?, 'Advance', ?, ?)",
                       {Db::newId(), id, adv.value("amount").toDouble(), method, user.name(), now});
            m_db->history(id, user.name(), "payment",
                          QString("Advance paid: %1 (%2)").arg(money(adv.value("amount").toDouble()), method));
        }
        m_db->commit();
        changed("ticket", id, user, QString("%1 received %2 (%3)").arg(user.name(), model, number));
        return HttpResponse::json(ticketFull(id), 201);
    });

    on(http, "PUT", "/api/v2/tickets/:id", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM tickets WHERE id = ? AND deleted_at = ''", {id}, &found);
        if (!found) return HttpResponse::error("Ticket not found", 404);
        const QJsonObject body = req.json();
        if (has(body, "version") && body.value("version").toInt() != cur.value("version").toInt())
            return HttpResponse::json(QJsonObject{{"error", "Someone else changed this ticket. It has been reloaded."},
                                                  {"current", ticketFull(id)}}, 409);

        struct F { const char* key; const char* label; };
        const F fields[] = {{"category", "Device type"}, {"model", "Model"}, {"serial", "Serial"}, {"problem", "Problem"},
                            {"condition", "Condition"}, {"unlock_code", "Unlock code"}, {"notes", "Notes"},
                            {"technician", "Technician"}, {"due_at", "Due date"}, {"warranty_days", "Warranty days"}};
        QStringList sets, changes;
        QVariantList binds;
        for (const F& f : fields) {
            if (!has(body, f.key)) continue;
            QString v = f.key == QString("warranty_days") ? QString::number(body.value(f.key).toInt()) : str(body, f.key);
            if (f.key == QString("due_at")) v = Db::normalizeDate(v);
            if (f.key == QString("category") && v.isEmpty()) v = "other";
            const QString old = cur.value(f.key).isDouble() ? QString::number(cur.value(f.key).toInt()) : cur.value(f.key).toString();
            if (v == old) continue;
            sets << QString("%1 = ?").arg(f.key);
            binds << v;
            if (f.key == QString("unlock_code"))
                changes << "Unlock code updated";
            else if (f.key == QString("due_at") || f.key == QString("notes") || f.key == QString("problem"))
                changes << QString("%1 changed").arg(f.label);
            else
                changes << QString("%1: %2 → %3").arg(f.label, old.isEmpty() ? QString("—") : old, v.isEmpty() ? QString("—") : v);
        }
        if (has(body, "accessories")) {
            const QString acc = joinAccessories(body.value("accessories"));
            if (acc != cur.value("accessories").toString()) {
                sets << "accessories = ?";
                binds << acc;
                changes << "Left with it: " + accessoriesText(acc);
            }
        }
        if (has(body, "client")) {
            QString name, phone, error;
            const QString clientId = resolveClient(body.value("client").toObject(), user, &name, &phone, &error);
            if (!error.isEmpty()) return HttpResponse::error(error, 400);
            if (clientId != cur.value("client_id").toString() || name != cur.value("client_name").toString()
                || phone != cur.value("client_phone").toString()) {
                sets << "client_id = ?" << "client_name = ?" << "client_phone = ?";
                binds << clientId << name << phone;
                changes << QString("Client: %1").arg(name);
            }
        }
        if (sets.isEmpty())
            return HttpResponse::json(ticketFull(id));
        sets << "version = version + 1" << "updated_at = ?";
        binds << Db::now() << id;
        m_db->begin();
        m_db->exec(QString("UPDATE tickets SET %1 WHERE id = ?").arg(sets.join(", ")), binds);
        const QJsonObject now = m_db->row("SELECT * FROM tickets WHERE id = ?", {id});
        const QString deviceId = now.value("device_id").toString();
        if (!deviceId.isEmpty())
            m_db->exec("UPDATE devices SET category = ?, model = ?, serial = ?, updated_at = ? WHERE id = ?",
                       {now.value("category").toString(), now.value("model").toString(), now.value("serial").toString(),
                        Db::now(), deviceId});
        for (const QString& c : changes)
            m_db->history(id, user.name(), "edit", c);
        m_db->commit();
        changed("ticket", id, user, QString("%1 edited %2").arg(user.name(), cur.value("number").toString()));
        return HttpResponse::json(ticketFull(id));
    });

    on(http, "POST", "/api/v2/tickets/:id/status", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM tickets WHERE id = ? AND deleted_at = ''", {id}, &found);
        if (!found) return HttpResponse::error("Ticket not found", 404);
        const QString key = str(req.json(), "status");
        const QString note = str(req.json(), "note");
        const QJsonObject next = stage(key);
        if (next.isEmpty()) return HttpResponse::error("Unknown stage", 400);
        if (!cur.value("closed_at").toString().isEmpty())
            return HttpResponse::error("This ticket is closed. Reopen it first.", 409);
        if (key == cur.value("status").toString())
            return HttpResponse::json(ticketFull(id));
        const QString from = stage(cur.value("status").toString()).value("name").toString();
        m_db->begin();
        m_db->exec("UPDATE tickets SET status = ?, version = version + 1, updated_at = ? WHERE id = ?", {key, Db::now(), id});
        const QString nextKind = next.value("kind").toString();
        if (nextKind == "ready" || nextKind == "cancelled")   // finished: the client hasn't been called about it yet
            m_db->exec("UPDATE tickets SET contact_status = '', contacted_at = '', pickup_at = '', call_again_at = '' WHERE id = ?", {id});
        m_db->history(id, user.name(), "status", QString("%1 → %2").arg(from.isEmpty() ? QString("—") : from,
                                                                        next.value("name").toString()), note);
        m_db->commit();
        changed("ticket", id, user, QString("%1 moved %2 to %3").arg(user.name(), cur.value("number").toString(),
                                                                       next.value("name").toString()));
        return HttpResponse::json(ticketFull(id));
    });

    on(http, "POST", "/api/v2/tickets/:id/pickup", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM tickets WHERE id = ? AND deleted_at = ''", {id}, &found);
        if (!found) return HttpResponse::error("Ticket not found", 404);
        if (!cur.value("closed_at").toString().isEmpty())
            return HttpResponse::error("This device was already picked up", 409);
        const QJsonObject body = req.json();
        const QString err = closeTicket(id, body, user.name(), user.username);
        if (!err.isEmpty()) return HttpResponse::error(err, 409);
        changed("ticket", id, user);   // the "picked up" notification tells the other computers
        return HttpResponse::json(ticketFull(id));
    });

    on(http, "POST", "/api/v2/tickets/:id/reopen", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        if (m_db->value("SELECT COUNT(*) FROM tickets WHERE id = ? AND deleted_at = ''", {id}).toInt() == 0)
            return HttpResponse::error("Ticket not found", 404);
        m_db->exec("UPDATE tickets SET closed_at = '', version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), id});
        m_db->history(id, user.name(), "reopen", "Ticket reopened");
        changed("ticket", id, user);
        return HttpResponse::json(ticketFull(id));
    });

    on(http, "DELETE", "/api/v2/tickets/:id", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        const QString number = m_db->value("SELECT number FROM tickets WHERE id = ? AND deleted_at = ''", {id}).toString();
        if (number.isEmpty()) return HttpResponse::error("Ticket not found", 404);
        m_db->exec("UPDATE tickets SET deleted_at = ?, updated_at = ? WHERE id = ?", {Db::now(), Db::now(), id});
        m_db->history(id, user.name(), "delete", "Ticket deleted");
        changed("ticket", id, user, QString("%1 deleted %2").arg(user.name(), number));
        return HttpResponse::json(QJsonObject{{"ok", true}});
    });

    // ---- Repair lines ----
    on(http, "POST", "/api/v2/tickets/:id/lines", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        if (m_db->value("SELECT COUNT(*) FROM tickets WHERE id = ? AND deleted_at = ''", {id}).toInt() == 0)
            return HttpResponse::error("Ticket not found", 404);
        const QJsonObject body = req.json();
        if (str(body, "description").isEmpty()) return HttpResponse::error("Describe the repair", 400);
        const int pos = m_db->value("SELECT COALESCE(MAX(position), -1) + 1 FROM lines WHERE ticket_id = ?", {id}).toInt();
        m_db->exec("INSERT INTO lines (id, ticket_id, description, price, done, position, created_at) VALUES (?, ?, ?, ?, 0, ?, ?)",
                   {Db::newId(), id, str(body, "description"), body.value("price").toDouble(), pos, Db::now()});
        m_db->exec("UPDATE tickets SET version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), id});
        m_db->history(id, user.name(), "repair", QString("Added %1 (%2)").arg(str(body, "description"),
                                                                             money(body.value("price").toDouble())));
        changed("ticket", id, user);
        return HttpResponse::json(ticketFull(id), 201);
    });

    on(http, "PUT", "/api/v2/lines/:id", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject l = m_db->row("SELECT * FROM lines WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Repair not found", 404);
        const QString ticketId = l.value("ticket_id").toString();
        const QJsonObject body = req.json();
        m_db->begin();
        if (has(body, "done") && body.value("done").toBool() != l.value("done").toBool()) {
            const bool done = body.value("done").toBool();
            m_db->exec("UPDATE lines SET done = ?, done_by = ?, done_at = ? WHERE id = ?",
                       {done ? 1 : 0, done ? user.name() : QString(), done ? Db::now() : QString(), l.value("id").toString()});
            m_db->history(ticketId, user.name(), "repair",
                          QString(done ? "Finished %1" : "Marked %1 as not done").arg(l.value("description").toString()));
        }
        if (has(body, "description") && str(body, "description") != l.value("description").toString() && !str(body, "description").isEmpty()) {
            m_db->exec("UPDATE lines SET description = ? WHERE id = ?", {str(body, "description"), l.value("id").toString()});
            m_db->history(ticketId, user.name(), "repair",
                          QString("Renamed %1 → %2").arg(l.value("description").toString(), str(body, "description")));
        }
        if (has(body, "price") && !qFuzzyCompare(body.value("price").toDouble() + 1, l.value("price").toDouble() + 1)) {
            m_db->exec("UPDATE lines SET price = ? WHERE id = ?", {body.value("price").toDouble(), l.value("id").toString()});
            m_db->history(ticketId, user.name(), "repair",
                          QString("Price of %1: %2 → %3").arg(l.value("description").toString(), money(l.value("price").toDouble()),
                                                             money(body.value("price").toDouble())));
        }
        m_db->exec("UPDATE tickets SET version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), ticketId});
        m_db->commit();
        changed("ticket", ticketId, user);
        return HttpResponse::json(ticketFull(ticketId));
    });

    on(http, "DELETE", "/api/v2/lines/:id", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject l = m_db->row("SELECT * FROM lines WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Repair not found", 404);
        const QString ticketId = l.value("ticket_id").toString();
        m_db->exec("DELETE FROM lines WHERE id = ?", {l.value("id").toString()});
        m_db->exec("UPDATE tickets SET version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), ticketId});
        m_db->history(ticketId, user.name(), "repair", QString("Removed %1").arg(l.value("description").toString()));
        changed("ticket", ticketId, user);
        return HttpResponse::json(ticketFull(ticketId));
    });

    // ---- Payments ----
    on(http, "POST", "/api/v2/tickets/:id/payments", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        if (m_db->value("SELECT COUNT(*) FROM tickets WHERE id = ? AND deleted_at = ''", {id}).toInt() == 0)
            return HttpResponse::error("Ticket not found", 404);
        const QJsonObject body = req.json();
        const double amount = body.value("amount").toDouble();
        if (amount <= 0) return HttpResponse::error("Enter an amount above zero", 400);
        const QString method = str(body, "method").isEmpty() ? QString("Cash") : str(body, "method");
        m_db->exec("INSERT INTO payments (id, ticket_id, amount, method, note, created_by, created_at) VALUES (?, ?, ?, ?, ?, ?, ?)",
                   {Db::newId(), id, amount, method, str(body, "note"), user.name(), Db::now()});
        m_db->exec("UPDATE tickets SET version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), id});
        m_db->history(id, user.name(), "payment", QString("Payment: %1 (%2)%3").arg(money(amount), method,
                      str(body, "note").isEmpty() ? QString() : " · " + str(body, "note")));
        changed("ticket", id, user);
        return HttpResponse::json(ticketFull(id), 201);
    });

    on(http, "DELETE", "/api/v2/payments/:id", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject p = m_db->row("SELECT * FROM payments WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Payment not found", 404);
        const QString ticketId = p.value("ticket_id").toString();
        m_db->exec("DELETE FROM payments WHERE id = ?", {p.value("id").toString()});
        m_db->exec("UPDATE tickets SET version = version + 1, updated_at = ? WHERE id = ?", {Db::now(), ticketId});
        m_db->history(ticketId, user.name(), "payment", QString("Removed payment of %1").arg(money(p.value("amount").toDouble())));
        changed("ticket", ticketId, user);
        return HttpResponse::json(ticketFull(ticketId));
    });

    // ---- Notes ----
    on(http, "POST", "/api/v2/tickets/:id/notes", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        if (m_db->value("SELECT COUNT(*) FROM tickets WHERE id = ? AND deleted_at = ''", {id}).toInt() == 0)
            return HttpResponse::error("Ticket not found", 404);
        const QString text = str(req.json(), "text");
        if (text.isEmpty()) return HttpResponse::error("Write something first", 400);
        m_db->history(id, user.name(), "note", text);
        m_db->exec("UPDATE tickets SET updated_at = ? WHERE id = ?", {Db::now(), id});
        changed("ticket", id, user);
        return HttpResponse::json(ticketFull(id), 201);
    });

    // ---- Photos ----
    on(http, "POST", "/api/v2/tickets/:id/photos", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        if (m_db->value("SELECT COUNT(*) FROM tickets WHERE id = ? AND deleted_at = ''", {id}).toInt() == 0)
            return HttpResponse::error("Ticket not found", 404);
        const QJsonObject body = req.json();
        const QByteArray data = QByteArray::fromBase64(body.value("data").toString().toLatin1());
        if (data.isEmpty()) return HttpResponse::error("The photo is empty", 400);
        if (data.size() > 8 * 1024 * 1024) return HttpResponse::error("The photo is too large", 413);
        const QString mime = str(body, "mime").isEmpty() ? QString("image/jpeg") : str(body, "mime");
        m_db->exec("INSERT INTO photos (id, ticket_id, caption, mime, data, created_by, created_at) VALUES (?, ?, ?, ?, ?, ?, ?)",
                   {Db::newId(), id, str(body, "caption"), mime, data, user.name(), Db::now()});
        m_db->history(id, user.name(), "photo",
                      str(body, "caption").isEmpty() ? QString("Added a photo") : "Added a photo: " + str(body, "caption"));
        changed("ticket", id, user);
        return HttpResponse::json(ticketFull(id), 201);
    });

    on(http, "GET", "/api/v2/photos/:id", Access::User, [this](HttpRequest& req, const AuthUser&) {
        QSqlQuery q(m_db->handle());
        q.prepare("SELECT mime, data FROM photos WHERE id = ?");
        q.addBindValue(req.param("id"));
        if (!q.exec() || !q.next()) return HttpResponse::error("Photo not found", 404);
        return HttpResponse::raw(q.value(1).toByteArray(), q.value(0).toString().toLatin1());
    });

    on(http, "DELETE", "/api/v2/photos/:id", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString ticketId = m_db->value("SELECT ticket_id FROM photos WHERE id = ?", {req.param("id")}).toString();
        if (ticketId.isEmpty()) return HttpResponse::error("Photo not found", 404);
        m_db->exec("DELETE FROM photos WHERE id = ?", {req.param("id")});
        m_db->history(ticketId, user.name(), "photo", "Removed a photo");
        changed("ticket", ticketId, user);
        return HttpResponse::json(ticketFull(ticketId));
    });

    // ---- Dashboard numbers ----
    on(http, "GET", "/api/v2/stats", Access::User, [this](HttpRequest& req, const AuthUser&) {
        const QString now = Db::now();
        const QString a = Db::normalizeDate(req.queryValue("day_start"));
        const QString b = Db::normalizeDate(req.queryValue("day_end"));
        const QString open = "t.deleted_at = '' AND t.closed_at = ''";
        const QString overdue = open + " AND t.due_at <> '' AND t.due_at < ? AND s.pauses_due = 0 AND s.kind NOT IN ('ready', 'cancelled')";
        const QString from = " FROM tickets t LEFT JOIN stages s ON s.key = t.status WHERE ";
        QJsonObject out;
        out["open"] = m_db->value("SELECT COUNT(*)" + from + open).toInt();
        out["ready"] = m_db->value("SELECT COUNT(*)" + from + open + " AND s.kind IN ('ready', 'cancelled')").toInt();
        out["overdue"] = m_db->value("SELECT COUNT(*)" + from + overdue, {now}).toInt();
        out["due_today"] = m_db->value("SELECT COUNT(*)" + from + open + " AND t.due_at >= ? AND t.due_at < ?", {a, b}).toInt();
        out["to_collect"] = m_db->value(
            "SELECT COALESCE(SUM((SELECT COALESCE(SUM(price),0) FROM lines l WHERE l.ticket_id = t.id) - "
            "(SELECT COALESCE(SUM(amount),0) FROM payments p WHERE p.ticket_id = t.id)), 0)" + from + open + " AND s.kind = 'ready'").toDouble();
        QJsonArray attention;
        for (const QJsonValue& v : m_db->rows("SELECT t.id" + from + overdue + " ORDER BY t.due_at LIMIT 15", {now})) {
            QJsonObject s = ticketSummary(v.toObject().value("id").toString());
            s["reason"] = "overdue";
            attention.append(s);
        }
        for (const QJsonValue& v : m_db->rows("SELECT t.id" + from + open + " AND t.due_at >= ? AND t.due_at < ? AND s.kind NOT IN ('ready','cancelled') ORDER BY t.due_at LIMIT 15",
                                              {qMax(a, now), b})) {
            QJsonObject s = ticketSummary(v.toObject().value("id").toString());
            s["reason"] = "due_today";
            attention.append(s);
        }
        out["attention"] = attention;
        return HttpResponse::json(out);
    });
}

// ---------------------------------------------------------------------------
// Clients
// ---------------------------------------------------------------------------

void Engine::clientRoutes(Router& http)
{
    const QString clientSelect =
        "SELECT c.*, "
        "(SELECT COUNT(*) FROM tickets t WHERE t.client_id = c.id AND t.deleted_at = '' AND t.closed_at = '') AS open_count, "
        "(SELECT COUNT(*) FROM tickets t WHERE t.client_id = c.id AND t.deleted_at = '' AND t.closed_at = '' "
        "  AND t.status IN (SELECT key FROM stages WHERE kind = 'ready')) AS ready_count, "
        "(SELECT COUNT(*) FROM tickets t WHERE t.client_id = c.id AND t.deleted_at = '') AS visit_count, "
        "(SELECT COALESCE(SUM(p.amount), 0) FROM payments p JOIN tickets t ON t.id = p.ticket_id "
        "  WHERE t.client_id = c.id AND t.deleted_at = '') AS total_paid "
        "FROM clients c ";

    on(http, "GET", "/api/v2/clients", Access::User, [this, clientSelect](HttpRequest& req, const AuthUser&) {
        const QString q = req.queryValue("q").trimmed();
        const QString filter = req.queryValue("filter");
        QString where = "WHERE c.deleted_at = '' ";
        QVariantList binds;
        if (!q.isEmpty()) {
            where += "AND (c.name LIKE ? OR c.phone LIKE ? OR c.email LIKE ? OR c.tax_id LIKE ? ";
            const QString like = '%' + q + '%';
            binds << like << like << like << like;
            if (Db::phoneKey(q).size() >= 3) {
                where += "OR c.phone_digits LIKE ? ";
                binds << '%' + Db::phoneKey(q) + '%';
            }
            where += ") ";
        }
        if (filter == "companies") where += "AND c.tax_id <> '' ";
        QString sql = clientSelect + where;
        if (filter == "open")
            sql = "SELECT * FROM (" + sql + ") WHERE open_count > 0";
        sql += " ORDER BY name COLLATE NOCASE LIMIT 1000";
        return HttpResponse::json(QJsonObject{{"items", m_db->rows(sql, binds)}});
    });

    on(http, "GET", "/api/v2/clients/lookup", Access::User, [this, clientSelect](HttpRequest& req, const AuthUser&) {
        const QString d = Db::phoneKey(req.queryValue("phone"));
        if (d.size() < 6) return HttpResponse::json(QJsonObject{{"client", QJsonValue()}});
        bool found = false;
        const QJsonObject c = m_db->row(clientSelect + "WHERE c.deleted_at = '' AND (c.phone_digits = ? OR c.phone_digits LIKE ?) "
                                                      "ORDER BY c.created_at LIMIT 1",
                                        {d, '%' + d}, &found);
        if (!found) return HttpResponse::json(QJsonObject{{"client", QJsonValue()}});
        const QString id = c.value("id").toString();
        QJsonObject out{{"client", c}};
        out["devices"] = m_db->rows(
            "SELECT d.*, (SELECT MAX(received_at) FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '') AS last_seen, "
            "(SELECT problem FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '' ORDER BY received_at DESC LIMIT 1) AS last_problem, "
            "(SELECT number FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '' ORDER BY received_at DESC LIMIT 1) AS last_number, "
            "(SELECT closed_at FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '' ORDER BY received_at DESC LIMIT 1) AS last_closed, "
            "(SELECT warranty_days FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '' ORDER BY received_at DESC LIMIT 1) AS last_warranty "
            "FROM devices d WHERE d.client_id = ? ORDER BY last_seen DESC", {id});
        return HttpResponse::json(out);
    });

    on(http, "GET", "/api/v2/clients/:id", Access::User, [this, clientSelect](HttpRequest& req, const AuthUser&) {
        bool found = false;
        const QJsonObject c = m_db->row(clientSelect + "WHERE c.id = ? AND c.deleted_at = ''", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Client not found", 404);
        QJsonObject out{{"client", c}};
        out["devices"] = m_db->rows(
            "SELECT d.*, (SELECT MAX(received_at) FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '') AS last_seen, "
            "(SELECT COUNT(*) FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '') AS visits, "
            "(SELECT t.status FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '' AND t.closed_at = '' ORDER BY received_at DESC LIMIT 1) AS open_status, "
            "(SELECT t.closed_at FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '' ORDER BY received_at DESC LIMIT 1) AS last_closed "
            "FROM devices d WHERE d.client_id = ? ORDER BY last_seen DESC", {req.param("id")});
        out["tickets"] = m_db->rows(QString(kTicketSummary) + "WHERE t.client_id = ? AND t.deleted_at = '' ORDER BY t.received_at DESC LIMIT 200",
                                    {req.param("id")});
        return HttpResponse::json(out);
    });

    on(http, "POST", "/api/v2/clients", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject b = req.json();
        if (str(b, "name").isEmpty()) return HttpResponse::error("Enter the client's name", 400);
        const QString digits = Db::phoneKey(str(b, "phone"));
        if (!digits.isEmpty()) {
            const QString existing = m_db->value("SELECT name FROM clients WHERE phone_digits = ? AND deleted_at = ''", {digits}).toString();
            if (!existing.isEmpty())
                return HttpResponse::error(QString("This phone number already belongs to %1").arg(existing), 409);
        }
        const QString id = Db::newId();
        m_db->exec("INSERT INTO clients (id, name, phone, phone_digits, email, tax_id, notes, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                   {id, str(b, "name"), str(b, "phone"), digits, str(b, "email"), str(b, "tax_id"), str(b, "notes"), Db::now(), Db::now()});
        changed("client", id, user);
        return HttpResponse::json(m_db->row("SELECT * FROM clients WHERE id = ?", {id}), 201);
    });

    on(http, "PUT", "/api/v2/clients/:id", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM clients WHERE id = ? AND deleted_at = ''", {id}, &found);
        if (!found) return HttpResponse::error("Client not found", 404);
        const QJsonObject b = req.json();
        auto pick = [&](const char* k) { return has(b, k) ? str(b, k) : cur.value(k).toString(); };
        const QString name = pick("name");
        if (name.isEmpty()) return HttpResponse::error("Enter the client's name", 400);
        const QString phone = pick("phone");
        const QString digits = Db::phoneKey(phone);
        if (!digits.isEmpty()) {
            const QString other = m_db->value("SELECT name FROM clients WHERE phone_digits = ? AND id <> ? AND deleted_at = ''", {digits, id}).toString();
            if (!other.isEmpty())
                return HttpResponse::error(QString("This phone number already belongs to %1").arg(other), 409);
        }
        m_db->begin();
        m_db->exec("UPDATE clients SET name = ?, phone = ?, phone_digits = ?, email = ?, tax_id = ?, notes = ?, updated_at = ? WHERE id = ?",
                   {name, phone, digits, pick("email"), pick("tax_id"), pick("notes"), Db::now(), id});
        // Open tickets keep showing the current name and phone.
        m_db->exec("UPDATE tickets SET client_name = ?, client_phone = ?, updated_at = ? WHERE client_id = ? AND closed_at = ''",
                   {name, phone, Db::now(), id});
        m_db->commit();
        changed("client", id, user);
        return HttpResponse::json(m_db->row("SELECT * FROM clients WHERE id = ?", {id}));
    });

    on(http, "DELETE", "/api/v2/clients/:id", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        const int open = m_db->value("SELECT COUNT(*) FROM tickets WHERE client_id = ? AND closed_at = '' AND deleted_at = ''", {id}).toInt();
        if (open > 0)
            return HttpResponse::error(QString("This client still has %1 open ticket(s)").arg(open), 409);
        m_db->exec("UPDATE clients SET deleted_at = ?, updated_at = ? WHERE id = ?", {Db::now(), Db::now(), id});
        changed("client", id, user);
        return HttpResponse::json(QJsonObject{{"ok", true}});
    });
}

// ---------------------------------------------------------------------------
// Devices
// ---------------------------------------------------------------------------

void Engine::deviceRoutes(Router& http)
{
    on(http, "GET", "/api/v2/devices", Access::User, [this](HttpRequest& req, const AuthUser&) {
        const QString q = req.queryValue("q").trimmed();
        QString where = "WHERE 1 = 1 ";
        QVariantList binds;
        if (!q.isEmpty()) {
            const QString like = '%' + q + '%';
            where += "AND (d.serial LIKE ? OR d.model LIKE ? OR c.name LIKE ? OR c.phone LIKE ? ";
            binds << like << like << like << like;
            if (Db::phoneKey(q).size() >= 3) {
                where += "OR c.phone_digits LIKE ? ";
                binds << '%' + Db::phoneKey(q) + '%';
            }
            where += ") ";
        }
        const QString sql =
            "SELECT d.*, COALESCE(c.name, '') AS client_name, COALESCE(c.phone, '') AS client_phone, "
            "(SELECT COUNT(*) FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '') AS visits, "
            "(SELECT MAX(received_at) FROM tickets t WHERE t.device_id = d.id AND t.deleted_at = '') AS last_seen "
            "FROM devices d LEFT JOIN clients c ON c.id = d.client_id " + where + "ORDER BY last_seen DESC LIMIT 300";
        return HttpResponse::json(QJsonObject{{"items", m_db->rows(sql, binds)}});
    });

    on(http, "GET", "/api/v2/devices/:id", Access::User, [this](HttpRequest& req, const AuthUser&) {
        bool found = false;
        const QJsonObject d = m_db->row("SELECT * FROM devices WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Device not found", 404);
        QJsonObject out{{"device", d}};
        out["client"] = m_db->row("SELECT * FROM clients WHERE id = ?", {d.value("client_id").toString()});
        QJsonArray tickets;
        for (const QJsonValue& v : m_db->rows(QString(kTicketSummary) + "WHERE t.device_id = ? AND t.deleted_at = '' ORDER BY t.received_at DESC",
                                              {d.value("id").toString()})) {
            QJsonObject t = v.toObject();
            t["lines"] = m_db->rows("SELECT description, price, done, done_by FROM lines WHERE ticket_id = ? ORDER BY position",
                                    {t.value("id").toString()});
            tickets.append(t);
        }
        out["tickets"] = tickets;
        return HttpResponse::json(out);
    });

    on(http, "PUT", "/api/v2/devices/:id", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM devices WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Device not found", 404);
        const QJsonObject b = req.json();
        auto pick = [&](const char* k) { return has(b, k) ? str(b, k) : cur.value(k).toString(); };
        m_db->exec("UPDATE devices SET category = ?, model = ?, serial = ?, notes = ?, updated_at = ? WHERE id = ?",
                   {pick("category"), pick("model"), pick("serial"), pick("notes"), Db::now(), req.param("id")});
        changed("device", req.param("id"), user);
        return HttpResponse::json(m_db->row("SELECT * FROM devices WHERE id = ?", {req.param("id")}));
    });
}

// ---------------------------------------------------------------------------
// Settings, stages, device types, templates, users, backups
// ---------------------------------------------------------------------------

void Engine::settingsRoutes(Router& http)
{
    on(http, "PUT", "/api/v2/settings", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        static const QSet<QString> allowed{
            "shop_name", "shop_address", "shop_phone", "shop_footer", "currency", "currency_decimals", "ticket_prefix",
            "require_phone", "advance_threshold", "warranty_days", "print_on_receive", "tech_own_only", "paper",
            "backup_interval_hours", "backup_keep", "notify_due_hours", "notify_stale_days", "call_again_hours"};
        const QJsonObject b = req.json();
        for (auto it = b.begin(); it != b.end(); ++it) {
            if (!allowed.contains(it.key())) continue;
            const QString v = it.value().isString() ? it.value().toString() : QString::number(it.value().toDouble());
            m_db->setSetting(it.key(), v.trimmed());
        }
        changed("settings", "settings", user);
        return HttpResponse::json(m_db->settings());
    });

    // ---- Stages ----
    on(http, "POST", "/api/v2/stages", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject b = req.json();
        if (str(b, "name").isEmpty()) return HttpResponse::error("Give the stage a name", 400);
        QString key = slug(str(b, "name"));
        for (int i = 2; !stage(key).isEmpty(); ++i) key = slug(str(b, "name")) + QString::number(i);
        const QString tone = tones().contains(str(b, "tone")) ? str(b, "tone") : QString("neutral");
        const QString kind = kinds().contains(str(b, "kind")) ? str(b, "kind") : QString("active");
        const int pos = m_db->value("SELECT COALESCE(MAX(position), -1) + 1 FROM stages").toInt();
        m_db->exec("INSERT INTO stages (key, name, tone, kind, position, pauses_due) VALUES (?, ?, ?, ?, ?, ?)",
                   {key, str(b, "name"), tone, kind, pos, b.value("pauses_due").toBool() ? 1 : 0});
        changed("settings", "stages", user);
        return HttpResponse::json(stage(key), 201);
    });

    on(http, "PUT", "/api/v2/stages/:key", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject cur = stage(req.param("key"));
        if (cur.isEmpty()) return HttpResponse::error("Stage not found", 404);
        const QJsonObject b = req.json();
        const QString name = has(b, "name") && !str(b, "name").isEmpty() ? str(b, "name") : cur.value("name").toString();
        const QString tone = tones().contains(str(b, "tone")) ? str(b, "tone") : cur.value("tone").toString();
        QString kind = kinds().contains(str(b, "kind")) ? str(b, "kind") : cur.value("kind").toString();
        if (cur.value("kind").toString() == "queue" && kind != "queue"
            && m_db->value("SELECT COUNT(*) FROM stages WHERE kind = 'queue'").toInt() <= 1)
            return HttpResponse::error("Keep at least one starting stage", 400);
        const int pauses = has(b, "pauses_due") ? (b.value("pauses_due").toBool() ? 1 : 0) : (cur.value("pauses_due").toBool() ? 1 : 0);
        m_db->exec("UPDATE stages SET name = ?, tone = ?, kind = ?, pauses_due = ? WHERE key = ?",
                   {name, tone, kind, pauses, req.param("key")});
        changed("settings", "stages", user);
        return HttpResponse::json(stage(req.param("key")));
    });

    on(http, "DELETE", "/api/v2/stages/:key", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject cur = stage(req.param("key"));
        if (cur.isEmpty()) return HttpResponse::error("Stage not found", 404);
        const int used = m_db->value("SELECT COUNT(*) FROM tickets WHERE status = ? AND deleted_at = ''", {req.param("key")}).toInt();
        if (used > 0)
            return HttpResponse::error(QString("%1 ticket(s) use this stage. Move them first.").arg(used), 409);
        if (cur.value("kind").toString() == "queue" && m_db->value("SELECT COUNT(*) FROM stages WHERE kind = 'queue'").toInt() <= 1)
            return HttpResponse::error("Keep at least one starting stage", 400);
        m_db->exec("DELETE FROM stages WHERE key = ?", {req.param("key")});
        changed("settings", "stages", user);
        return HttpResponse::json(QJsonObject{{"ok", true}});
    });

    on(http, "POST", "/api/v2/stages/order", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        int pos = 0;
        m_db->begin();
        for (const QJsonValue& v : req.json().value("keys").toArray())
            m_db->exec("UPDATE stages SET position = ? WHERE key = ?", {pos++, v.toString()});
        m_db->commit();
        changed("settings", "stages", user);
        return HttpResponse::json(QJsonObject{{"stages", m_db->rows("SELECT * FROM stages ORDER BY position")}});
    });

    // ---- Device types ----
    on(http, "POST", "/api/v2/categories", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject b = req.json();
        if (str(b, "name").isEmpty()) return HttpResponse::error("Give the device type a name", 400);
        QString key = slug(str(b, "name"));
        for (int i = 2; m_db->value("SELECT COUNT(*) FROM categories WHERE key = ?", {key}).toInt() > 0; ++i)
            key = slug(str(b, "name")) + QString::number(i);
        const int pos = m_db->value("SELECT COALESCE(MAX(position), -1) + 1 FROM categories").toInt();
        m_db->exec("INSERT INTO categories (key, name, icon, position, pinned) VALUES (?, ?, ?, ?, ?)",
                   {key, str(b, "name"), str(b, "icon").isEmpty() ? QString("chip") : str(b, "icon"), pos,
                    b.value("pinned").toBool() ? 1 : 0});
        changed("settings", "categories", user);
        return HttpResponse::json(m_db->row("SELECT * FROM categories WHERE key = ?", {key}), 201);
    });

    on(http, "PUT", "/api/v2/categories/:key", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM categories WHERE key = ?", {req.param("key")}, &found);
        if (!found) return HttpResponse::error("Device type not found", 404);
        const QJsonObject b = req.json();
        m_db->exec("UPDATE categories SET name = ?, icon = ?, pinned = ? WHERE key = ?",
                   {str(b, "name").isEmpty() ? cur.value("name").toString() : str(b, "name"),
                    str(b, "icon").isEmpty() ? cur.value("icon").toString() : str(b, "icon"),
                    has(b, "pinned") ? (b.value("pinned").toBool() ? 1 : 0) : (cur.value("pinned").toBool() ? 1 : 0),
                    req.param("key")});
        changed("settings", "categories", user);
        return HttpResponse::json(m_db->row("SELECT * FROM categories WHERE key = ?", {req.param("key")}));
    });

    on(http, "DELETE", "/api/v2/categories/:key", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QString key = req.param("key");
        if (key == "other") return HttpResponse::error("\"Other electronics\" is always kept", 400);
        const int used = m_db->value("SELECT COUNT(*) FROM devices WHERE category = ?", {key}).toInt()
                       + m_db->value("SELECT COUNT(*) FROM tickets WHERE category = ? AND deleted_at = ''", {key}).toInt();
        if (used > 0)
            return HttpResponse::error("Devices already use this type. Rename it instead, or pin/unpin it.", 409);
        m_db->exec("DELETE FROM categories WHERE key = ?", {key});
        changed("settings", "categories", user);
        return HttpResponse::json(QJsonObject{{"ok", true}});
    });

    on(http, "POST", "/api/v2/categories/order", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        int pos = 0;
        m_db->begin();
        for (const QJsonValue& v : req.json().value("keys").toArray())
            m_db->exec("UPDATE categories SET position = ? WHERE key = ?", {pos++, v.toString()});
        m_db->commit();
        changed("settings", "categories", user);
        return HttpResponse::json(QJsonObject{{"categories", m_db->rows("SELECT * FROM categories ORDER BY position")}});
    });

    // ---- Repair templates ----
    on(http, "POST", "/api/v2/templates", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject b = req.json();
        if (str(b, "name").isEmpty()) return HttpResponse::error("Give the template a name", 400);
        const QString id = Db::newId();
        const int pos = m_db->value("SELECT COALESCE(MAX(position), -1) + 1 FROM templates").toInt();
        m_db->exec("INSERT INTO templates (id, name, price, category, position) VALUES (?, ?, ?, ?, ?)",
                   {id, str(b, "name"), b.value("price").toDouble(), str(b, "category"), pos});
        changed("settings", "templates", user);
        return HttpResponse::json(m_db->row("SELECT * FROM templates WHERE id = ?", {id}), 201);
    });

    on(http, "PUT", "/api/v2/templates/:id", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM templates WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("Template not found", 404);
        const QJsonObject b = req.json();
        m_db->exec("UPDATE templates SET name = ?, price = ?, category = ? WHERE id = ?",
                   {str(b, "name").isEmpty() ? cur.value("name").toString() : str(b, "name"),
                    has(b, "price") ? b.value("price").toDouble() : cur.value("price").toDouble(),
                    has(b, "category") ? str(b, "category") : cur.value("category").toString(), req.param("id")});
        changed("settings", "templates", user);
        return HttpResponse::json(m_db->row("SELECT * FROM templates WHERE id = ?", {req.param("id")}));
    });

    on(http, "DELETE", "/api/v2/templates/:id", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        m_db->exec("DELETE FROM templates WHERE id = ?", {req.param("id")});
        changed("settings", "templates", user);
        return HttpResponse::json(QJsonObject{{"ok", true}});
    });

    // ---- Users ----
    on(http, "GET", "/api/v2/users", Access::Admin, [this](HttpRequest&, const AuthUser&) {
        return HttpResponse::json(QJsonObject{{"items", m_db->rows(
            "SELECT id, username, display_name, role, is_active, must_change, created_at FROM users ORDER BY username")}});
    });

    on(http, "PUT", "/api/v2/users/:id", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM users WHERE id = ?", {req.param("id")}, &found);
        if (!found) return HttpResponse::error("User not found", 404);
        const QJsonObject b = req.json();
        const QString role = roles().contains(str(b, "role")) ? str(b, "role") : cur.value("role").toString();
        const bool active = has(b, "is_active") ? b.value("is_active").toBool() : cur.value("is_active").toBool();
        if (cur.value("role").toString() == "Admin" && (role != "Admin" || !active)
            && m_db->value("SELECT COUNT(*) FROM users WHERE role = 'Admin' AND is_active = 1").toInt() <= 1)
            return HttpResponse::error("Keep at least one active administrator", 400);
        m_db->exec("UPDATE users SET display_name = ?, role = ?, is_active = ? WHERE id = ?",
                   {has(b, "display_name") ? str(b, "display_name") : cur.value("display_name").toString(), role,
                    active ? 1 : 0, req.param("id")});
        changed("settings", "users", user);
        return HttpResponse::json(m_db->row("SELECT id, username, display_name, role, is_active FROM users WHERE id = ?", {req.param("id")}));
    });

    // ---- Backups ----
    on(http, "GET", "/api/v2/backups", Access::Admin, [this](HttpRequest&, const AuthUser&) {
        return HttpResponse::json(m_backup->status());
    });

    on(http, "POST", "/api/v2/backups", Access::Admin, [this](HttpRequest&, const AuthUser&) {
        QString error;
        if (!m_backup->runNow(&error))
            return HttpResponse::error("Backup failed: " + error, 500);
        return HttpResponse::json(m_backup->status(), 201);
    });
}

// ---------------------------------------------------------------------------
// Reports
// ---------------------------------------------------------------------------

void Engine::reportRoutes(Router& http)
{
    on(http, "GET", "/api/v2/reports", Access::User, [this](HttpRequest& req, const AuthUser&) {
        const int months = qBound(1, req.queryValue("months").isEmpty() ? 6 : req.queryValue("months").toInt(), 24);
        const int tz = qBound(-14 * 60, req.queryValue("tz").toInt(), 14 * 60);
        const QString shift = QString("'%1%2 minutes'").arg(tz >= 0 ? "+" : "").arg(tz);
        const QString since = QDateTime::currentDateTimeUtc().addMonths(-months).toString(Qt::ISODate);
        QJsonObject out;
        const QString m = "strftime('%Y-%m', datetime(%1, " + shift + "))";
        out["received"] = m_db->rows(QString("SELECT %1 AS month, COUNT(*) AS count FROM tickets WHERE deleted_at = '' AND received_at >= ? GROUP BY month")
                                         .arg(QString(m).arg("received_at")), {since});
        out["finished"] = m_db->rows(QString("SELECT %1 AS month, COUNT(*) AS count FROM tickets WHERE deleted_at = '' AND closed_at <> '' AND closed_at >= ? GROUP BY month")
                                         .arg(QString(m).arg("closed_at")), {since});
        out["collected"] = m_db->rows(QString("SELECT %1 AS month, SUM(p.amount) AS amount FROM payments p JOIN tickets t ON t.id = p.ticket_id "
                                              "WHERE t.deleted_at = '' AND p.created_at >= ? GROUP BY month")
                                          .arg(QString(m).arg("p.created_at")), {since});
        out["categories"] = m_db->rows("SELECT category, COUNT(*) AS count FROM tickets WHERE deleted_at = '' AND received_at >= ? "
                                       "GROUP BY category ORDER BY count DESC", {since});
        out["technicians"] = m_db->rows("SELECT done_by AS name, COUNT(*) AS count FROM lines l JOIN tickets t ON t.id = l.ticket_id "
                                        "WHERE t.deleted_at = '' AND l.done = 1 AND l.done_at >= ? AND done_by <> '' GROUP BY done_by ORDER BY count DESC", {since});
        out["avg_days"] = m_db->value("SELECT AVG(julianday(closed_at) - julianday(received_at)) FROM tickets "
                                      "WHERE deleted_at = '' AND closed_at <> '' AND closed_at >= ?", {since}, 0).toDouble();
        out["unpaid"] = m_db->value(
            "SELECT COALESCE(SUM(owed), 0) FROM (SELECT (SELECT COALESCE(SUM(price),0) FROM lines l WHERE l.ticket_id = t.id) - "
            "(SELECT COALESCE(SUM(amount),0) FROM payments p WHERE p.ticket_id = t.id) AS owed FROM tickets t "
            "WHERE t.deleted_at = '' AND t.closed_at <> '') WHERE owed > 0.0005").toDouble();
        return HttpResponse::json(out);
    });
}

// ---------------------------------------------------------------------------
// Import from Fixly 1.x (the desktop reads its old fixly.db and sends it here)
// ---------------------------------------------------------------------------

void Engine::importRoutes(Router& http)
{
    on(http, "POST", "/api/v2/import", Access::Admin, [this](HttpRequest& req, const AuthUser& user) {
        const QJsonObject b = req.json();
        const QString prefix = str(b, "number_prefix").isEmpty() ? m_db->setting("ticket_prefix", "R-") : str(b, "number_prefix");
        const QHash<QString, QString> statusMap{{"In Queue", "queue"}, {"In Progress", "progress"},
                                                {"Waiting for Parts", "parts"}, {"Waiting for Client", "client"},
                                                {"Repaired", "ready"}, {"Unrepairable", "unrepairable"}};
        auto guessCategory = [](const QString& name) {
            const QString n = name.toLower();
            auto any = [&](std::initializer_list<const char*> words) {
                for (const char* w : words) if (n.contains(QLatin1String(w))) return true;
                return false;
            };
            if (any({"ipad", "tablet", "tab "})) return QString("tablet");
            if (any({"iphone", "samsung", "galaxy", "xiaomi", "redmi", "huawei", "oppo", "phone", "nokia", "realme", "infinix", "tecno"})) return QString("phone");
            if (any({"laptop", "thinkpad", "pavilion", "macbook", "inspiron", "latitude", "vivobook", "ideapad", "notebook", "elitebook", "probook"})) return QString("laptop");
            if (any({"ps2", "ps3", "ps4", "ps5", "playstation", "xbox", "nintendo", "switch"})) return QString("console");
            if (any({"manette", "controller", "joystick", "dualshock", "dualsense"})) return QString("controller");
            if (any({"pc", "desktop", "tower", "unite", "unité"})) return QString("desktop");
            if (any({"tv", "monitor", "ecran", "écran", "screen"})) return QString("tv");
            if (any({"speaker", "baffle", "jbl", "enceinte", "haut-parleur"})) return QString("speaker");
            if (any({"carte", "board", "pcb"})) return QString("board");
            if (any({"printer", "imprimante"})) return QString("printer");
            return QString("other");
        };

        int clients = 0, tickets = 0, skipped = 0, accounts = 0;
        m_db->begin();
        QHash<QString, QString> clientIds;   // v1 id -> new id
        for (const QJsonValue& v : b.value("clients").toArray()) {
            const QJsonObject c = v.toObject();
            const QString digits = Db::phoneKey(str(c, "phone"));
            QString id = digits.isEmpty() ? QString()
                : m_db->value("SELECT id FROM clients WHERE phone_digits = ? AND deleted_at = ''", {digits}).toString();
            if (id.isEmpty()) {
                id = Db::newId();
                const QString created = Db::normalizeDate(str(c, "created_at")).isEmpty() ? Db::now() : Db::normalizeDate(str(c, "created_at"));
                m_db->exec("INSERT INTO clients (id, name, phone, phone_digits, email, tax_id, notes, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                           {id, str(c, "name"), str(c, "phone"), digits, str(c, "email"), str(c, "tax_id"), str(c, "notes"), created, Db::now()});
                ++clients;
            }
            clientIds.insert(QString::number(c.value("id").toInteger()), id);
        }
        QHash<QString, QString> ticketIds;
        int maxNumber = 0;
        for (const QJsonValue& v : b.value("tickets").toArray()) {
            const QJsonObject t = v.toObject();
            const qint64 oldId = t.value("id").toInteger();
            const QString number = prefix + QString::number(oldId);
            if (m_db->value("SELECT COUNT(*) FROM tickets WHERE number = ?", {number}).toInt() > 0) {
                ++skipped;
                continue;
            }
            maxNumber = qMax<qint64>(maxNumber, oldId);
            const QString clientId = clientIds.value(QString::number(t.value("client_id").toInteger()));
            const QString name = str(t, "device_name");
            const QString category = guessCategory(name);
            QJsonObject dev{{"category", category}, {"model", name}, {"serial", str(t, "serial_number")}};
            const QString deviceId = resolveDevice(dev, clientId);
            const QString received = Db::normalizeDate(str(t, "created_date")).isEmpty() ? Db::now() : Db::normalizeDate(str(t, "created_date"));
            const QString updated = Db::normalizeDate(str(t, "updated_at")).isEmpty() ? received : Db::normalizeDate(str(t, "updated_at"));
            const QString id = Db::newId();
            QString clientName = str(t, "client_name");
            QString clientPhone = str(t, "client_phone");
            if (clientName.isEmpty() && !clientId.isEmpty())
                clientName = m_db->value("SELECT name FROM clients WHERE id = ?", {clientId}).toString();
            if (clientName.isEmpty()) clientName = "Walk-in";
            m_db->exec("INSERT INTO tickets (id, number, client_id, device_id, client_name, client_phone, category, model, serial, problem, "
                       "notes, status, received_by, received_at, due_at, closed_at, warranty_days, version, updated_at) "
                       "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, '', ?, ?, 'Fixly 1.x', ?, ?, ?, 0, 1, ?)",
                       {id, number, clientId, deviceId, clientName, clientPhone, category, name, str(t, "serial_number"),
                        str(t, "notes"), statusMap.value(str(t, "status"), firstQueueStage()), received,
                        Db::normalizeDate(str(t, "due_date")), t.value("is_picked_up").toInt() ? updated : QString(), updated});
            ticketIds.insert(QString::number(oldId), id);
            m_db->history(id, user.name(), "import", "Imported from Fixly 1.x");
            ++tickets;
        }
        int pos = 0;
        for (const QJsonValue& v : b.value("repairs").toArray()) {
            const QJsonObject r = v.toObject();
            const QString tid = ticketIds.value(QString::number(r.value("ticket_id").toInteger()));
            if (tid.isEmpty()) continue;
            const bool done = r.value("is_completed").toInt() != 0;
            m_db->exec("INSERT INTO lines (id, ticket_id, description, price, done, done_by, done_at, position, created_at) VALUES (?, ?, ?, 0, ?, ?, ?, ?, ?)",
                       {Db::newId(), tid, str(r, "description"), done ? 1 : 0, done ? QString("Fixly 1.x") : QString(),
                        done ? Db::normalizeDate(str(r, "completed_date")) : QString(), pos++, Db::now()});
        }
        for (const QJsonValue& v : b.value("history").toArray()) {
            const QJsonObject h = v.toObject();
            const QString tid = ticketIds.value(QString::number(h.value("ticket_id").toInteger()));
            if (tid.isEmpty()) continue;
            m_db->exec("INSERT INTO history (ticket_id, at, actor, action, details) VALUES (?, ?, 'Fixly 1.x', ?, ?)",
                       {tid, Db::normalizeDate(str(h, "timestamp")).isEmpty() ? Db::now() : Db::normalizeDate(str(h, "timestamp")),
                        str(h, "action_type").toLower(), str(h, "details")});
        }
        for (const QJsonValue& v : b.value("accounts").toArray()) {
            const QJsonObject a = v.toObject();
            if (str(a, "username").isEmpty() || m_db->value("SELECT COUNT(*) FROM users WHERE username = ?", {str(a, "username")}).toInt() > 0)
                continue;
            const QString role = roles().contains(str(a, "role")) ? str(a, "role") : QString("Technician");
            m_db->exec("INSERT INTO users (id, username, password_hash, role, display_name, is_active, must_change, created_at) VALUES (?, ?, ?, ?, ?, ?, 0, ?)",
                       {Db::newId(), str(a, "username"), str(a, "password_hash"), role, str(a, "display_name"),
                        a.value("is_active").toInt(1) ? 1 : 0, Db::now()});
            ++accounts;
        }
        const int next = m_db->value("SELECT value FROM meta WHERE key = 'next_number'", {}, 1001).toInt();
        if (maxNumber + 1 > next)
            m_db->exec("INSERT INTO meta (key, value) VALUES ('next_number', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
                       {QString::number(maxNumber + 1)});
        m_db->commit();
        changed("ticket", "", user, "Import finished");
        return HttpResponse::json(QJsonObject{{"clients", clients}, {"tickets", tickets}, {"skipped", skipped}, {"accounts", accounts}});
    });
}

// ---------------------------------------------------------------------------
// Calling the client, and notifications
// ---------------------------------------------------------------------------

void Engine::noticeRoutes(Router& http)
{
    // "I called the client": what they said, and when they'll come.
    on(http, "POST", "/api/v2/tickets/:id/contact", Access::User, [this](HttpRequest& req, const AuthUser& user) {
        const QString id = req.param("id");
        bool found = false;
        const QJsonObject cur = m_db->row("SELECT * FROM tickets WHERE id = ? AND deleted_at = ''", {id}, &found);
        if (!found) return HttpResponse::error("Ticket not found", 404);
        const QJsonObject body = req.json();
        const QString result = str(body, "result");
        if (result != "will_come" && result != "no_answer")
            return HttpResponse::error("Say whether the client will come or didn't answer", 400);
        const QString pickup = result == "will_come" ? Db::normalizeDate(str(body, "pickup_at")) : QString();
        QString again;
        if (result == "will_come") {
            again = pickup;   // remind to call again if they haven't come by then
        } else {
            const int hours = qBound(1, m_db->setting("call_again_hours", "3").toInt(), 240);
            again = QDateTime::currentDateTimeUtc().addSecs(hours * 3600).toString(Qt::ISODate);
        }
        const QString now = Db::now();
        m_db->exec("UPDATE tickets SET contact_status = ?, contacted_at = ?, pickup_at = ?, call_again_at = ?, "
                   "version = version + 1, updated_at = ? WHERE id = ?",
                   {result, now, pickup, again, now, id});
        QString details;
        if (result == "no_answer") details = "Called the client: no answer";
        else if (pickup.isEmpty()) details = "Called the client: they'll come to pick it up";
        else details = "Called the client: they'll come " + QDateTime::fromString(pickup, Qt::ISODate).toLocalTime().toString("ddd dd/MM HH:mm");
        m_db->history(id, user.name(), "contact", details, str(body, "note"));
        changed("ticket", id, user, QString("%1 called the client of %2").arg(user.name(), cur.value("number").toString()));
        return HttpResponse::json(ticketFull(id));
    });

    // Everything that needs attention now. Built from the tickets on each
    // request (so it is always current), plus one-off events from notice_log.
    on(http, "GET", "/api/v2/notifications", Access::User, [this](HttpRequest&, const AuthUser& user) {
        const QDateTime nowDt = QDateTime::currentDateTimeUtc();
        const QString now = nowDt.toString(Qt::ISODate);
        const int dueHours = qBound(1, m_db->setting("notify_due_hours", "2").toInt(), 72);
        const int staleDays = qBound(1, m_db->setting("notify_stale_days", "3").toInt(), 60);
        const QString soon = nowDt.addSecs(dueHours * 3600).toString(Qt::ISODate);
        const QString staleBefore = nowDt.addDays(-staleDays).toString(Qt::ISODate);

        QJsonArray items;
        auto add = [&](const QJsonObject& t, const QString& type, const QString& at, const QString& keyPart, int rank) {
            QJsonObject n{{"key", type + ":" + t.value("id").toString() + ":" + keyPart},
                          {"type", type}, {"rank", rank}, {"at", at},
                          {"ticket_id", t.value("id").toString()}, {"number", t.value("number").toString()},
                          {"model", t.value("model").toString()}, {"category", t.value("category").toString()},
                          {"client_name", t.value("client_name").toString()}, {"client_phone", t.value("client_phone").toString()},
                          {"kind", t.value("kind").toString()}, {"stage_name", t.value("stage_name").toString()},
                          {"due_at", t.value("due_at").toString()}, {"pickup_at", t.value("pickup_at").toString()},
                          {"contact_status", t.value("contact_status").toString()}, {"stage_since", t.value("stage_since").toString()}};
            items.append(n);
        };
        const QJsonArray open = m_db->rows(
            "SELECT t.id, t.number, t.model, t.category, t.client_name, t.client_phone, t.due_at, t.contact_status, "
            "t.contacted_at, t.pickup_at, t.call_again_at, s.kind, s.pauses_due, s.name AS stage_name, "
            "COALESCE((SELECT MAX(h.at) FROM history h WHERE h.ticket_id = t.id AND h.action = 'status'), t.received_at) AS stage_since "
            "FROM tickets t LEFT JOIN stages s ON s.key = t.status WHERE t.deleted_at = '' AND t.closed_at = ''");
        for (const QJsonValue& v : open) {
            const QJsonObject t = v.toObject();
            const QString kind = t.value("kind").toString();
            const QString since = t.value("stage_since").toString();
            if (kind == "ready" || kind == "cancelled") {
                const QString again = t.value("call_again_at").toString();
                if (!again.isEmpty() && again <= now)
                    add(t, "call_again", again, again, 0);                 // didn't come / didn't answer
                else if (t.value("contacted_at").toString().isEmpty())
                    add(t, "call", since, since, 2);                       // finished, client not called yet
                else if (since < staleBefore && !(again > now))
                    add(t, "stale", since, since, 4);                      // waiting too long for pickup
            } else if (!t.value("due_at").toString().isEmpty() && t.value("pauses_due").toInt() == 0) {
                const QString due = t.value("due_at").toString();
                if (due < now) add(t, "overdue", due, due, 1);
                else if (due <= soon) add(t, "due_soon", due, due, 3);
            }
        }
        for (const QJsonValue& v : m_db->rows("SELECT * FROM notice_log WHERE created_at >= ? ORDER BY id DESC LIMIT 50",
                                              {nowDt.addDays(-7).toString(Qt::ISODate)})) {
            const QJsonObject l = v.toObject();
            QJsonObject n{{"key", "log:" + QString::number(l.value("id").toInt())}, {"type", l.value("kind").toString()}, {"rank", 5},
                          {"at", l.value("created_at").toString()}, {"ticket_id", l.value("ticket_id").toString()},
                          {"title", l.value("title").toString()}, {"subtitle", l.value("subtitle").toString()}};
            items.append(n);
        }

        // Per-user read / dismissed state.
        QHash<QString, QPair<bool, bool>> state;
        for (const QJsonValue& v : m_db->rows("SELECT key, read_at, dismissed FROM notice_reads WHERE username = ?", {user.username})) {
            const QJsonObject r = v.toObject();
            state.insert(r.value("key").toString(), {!r.value("read_at").toString().isEmpty(), r.value("dismissed").toInt() != 0});
        }
        QList<QJsonObject> list;
        int unread = 0;
        for (const QJsonValue& v : items) {
            QJsonObject n = v.toObject();
            const auto st = state.value(n.value("key").toString(), {false, false});
            if (st.second) continue;
            n["read"] = st.first;
            if (!st.first) ++unread;
            list << n;
        }
        std::sort(list.begin(), list.end(), [](const QJsonObject& a, const QJsonObject& b) {
            const int ra = a.value("rank").toInt(), rb = b.value("rank").toInt();
            if (ra != rb) return ra < rb;
            if (ra == 3) return a.value("at").toString() < b.value("at").toString();   // soonest due first
            return a.value("at").toString() > b.value("at").toString();
        });
        QJsonArray out;
        for (const QJsonObject& n : list) out.append(n);
        return HttpResponse::json(QJsonObject{{"items", out}, {"unread", unread}, {"now", now}});
    });

    auto mark = [this](HttpRequest& req, const AuthUser& user, bool dismiss) {
        const QJsonArray keys = req.json().value("keys").toArray();
        const QString now = Db::now();
        m_db->begin();
        for (const QJsonValue& k : keys) {
            const QString key = k.toString();
            if (key.isEmpty()) continue;
            m_db->exec("INSERT OR IGNORE INTO notice_reads (username, key) VALUES (?, ?)", {user.username, key});
            m_db->exec(dismiss ? "UPDATE notice_reads SET read_at = CASE WHEN read_at = '' THEN ? ELSE read_at END, dismissed = 1 "
                                 "WHERE username = ? AND key = ?"
                               : "UPDATE notice_reads SET read_at = CASE WHEN read_at = '' THEN ? ELSE read_at END "
                                 "WHERE username = ? AND key = ?",
                       {now, user.username, key});
        }
        m_db->commit();
        return HttpResponse::json(QJsonObject{{"ok", true}});
    };
    on(http, "POST", "/api/v2/notifications/read", Access::User,
       [mark](HttpRequest& req, const AuthUser& user) { return mark(req, user, false); });
    on(http, "POST", "/api/v2/notifications/dismiss", Access::User,
       [mark](HttpRequest& req, const AuthUser& user) { return mark(req, user, true); });
}
