#include "Db.h"

#include <QDateTime>
#include <QJsonValue>
#include <QRandomGenerator>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QUuid>

namespace {

constexpr int SchemaVersion = 2;

const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS users (
  id TEXT PRIMARY KEY,
  username TEXT NOT NULL UNIQUE COLLATE NOCASE,
  password_hash TEXT NOT NULL,
  role TEXT NOT NULL DEFAULT 'Technician',
  display_name TEXT NOT NULL DEFAULT '',
  is_active INTEGER NOT NULL DEFAULT 1,
  must_change INTEGER NOT NULL DEFAULT 0,
  created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS sessions (
  token_hash TEXT PRIMARY KEY,
  refresh_hash TEXT UNIQUE NOT NULL,
  user_id TEXT NOT NULL,
  created_at TEXT NOT NULL,
  access_expires_at TEXT NOT NULL,
  refresh_expires_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS stages (
  key TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  tone TEXT NOT NULL DEFAULT 'neutral',
  kind TEXT NOT NULL DEFAULT 'active',
  position INTEGER NOT NULL DEFAULT 0,
  pauses_due INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS categories (
  key TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  icon TEXT NOT NULL DEFAULT 'chip',
  position INTEGER NOT NULL DEFAULT 0,
  pinned INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS templates (
  id TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  price REAL NOT NULL DEFAULT 0,
  category TEXT NOT NULL DEFAULT '',
  position INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS clients (
  id TEXT PRIMARY KEY,
  name TEXT NOT NULL DEFAULT '',
  phone TEXT NOT NULL DEFAULT '',
  phone_digits TEXT NOT NULL DEFAULT '',
  email TEXT NOT NULL DEFAULT '',
  tax_id TEXT NOT NULL DEFAULT '',
  notes TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL,
  deleted_at TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS idx_clients_phone ON clients(phone_digits);
CREATE TABLE IF NOT EXISTS devices (
  id TEXT PRIMARY KEY,
  client_id TEXT NOT NULL DEFAULT '',
  category TEXT NOT NULL DEFAULT 'other',
  model TEXT NOT NULL DEFAULT '',
  serial TEXT NOT NULL DEFAULT '',
  notes TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_devices_client ON devices(client_id);
CREATE INDEX IF NOT EXISTS idx_devices_serial ON devices(serial);
CREATE TABLE IF NOT EXISTS tickets (
  id TEXT PRIMARY KEY,
  number TEXT NOT NULL UNIQUE,
  client_id TEXT NOT NULL DEFAULT '',
  device_id TEXT NOT NULL DEFAULT '',
  client_name TEXT NOT NULL DEFAULT '',
  client_phone TEXT NOT NULL DEFAULT '',
  category TEXT NOT NULL DEFAULT 'other',
  model TEXT NOT NULL DEFAULT '',
  serial TEXT NOT NULL DEFAULT '',
  problem TEXT NOT NULL DEFAULT '',
  condition TEXT NOT NULL DEFAULT '',
  accessories TEXT NOT NULL DEFAULT '',
  unlock_code TEXT NOT NULL DEFAULT '',
  notes TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL DEFAULT 'queue',
  technician TEXT NOT NULL DEFAULT '',
  received_by TEXT NOT NULL DEFAULT '',
  received_at TEXT NOT NULL,
  due_at TEXT NOT NULL DEFAULT '',
  closed_at TEXT NOT NULL DEFAULT '',
  warranty_days INTEGER NOT NULL DEFAULT 0,
  version INTEGER NOT NULL DEFAULT 1,
  updated_at TEXT NOT NULL,
  deleted_at TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS idx_tickets_client ON tickets(client_id);
CREATE INDEX IF NOT EXISTS idx_tickets_device ON tickets(device_id);
CREATE INDEX IF NOT EXISTS idx_tickets_closed ON tickets(closed_at);
CREATE TABLE IF NOT EXISTS lines (
  id TEXT PRIMARY KEY,
  ticket_id TEXT NOT NULL,
  description TEXT NOT NULL DEFAULT '',
  price REAL NOT NULL DEFAULT 0,
  done INTEGER NOT NULL DEFAULT 0,
  done_by TEXT NOT NULL DEFAULT '',
  done_at TEXT NOT NULL DEFAULT '',
  position INTEGER NOT NULL DEFAULT 0,
  created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_lines_ticket ON lines(ticket_id);
CREATE TABLE IF NOT EXISTS payments (
  id TEXT PRIMARY KEY,
  ticket_id TEXT NOT NULL,
  amount REAL NOT NULL DEFAULT 0,
  method TEXT NOT NULL DEFAULT 'Cash',
  note TEXT NOT NULL DEFAULT '',
  created_by TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_payments_ticket ON payments(ticket_id);
CREATE TABLE IF NOT EXISTS history (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  ticket_id TEXT NOT NULL,
  at TEXT NOT NULL,
  actor TEXT NOT NULL DEFAULT '',
  action TEXT NOT NULL DEFAULT '',
  details TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS idx_history_ticket ON history(ticket_id);
CREATE TABLE IF NOT EXISTS photos (
  id TEXT PRIMARY KEY,
  ticket_id TEXT NOT NULL,
  caption TEXT NOT NULL DEFAULT '',
  mime TEXT NOT NULL DEFAULT 'image/jpeg',
  data BLOB NOT NULL,
  created_by TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_photos_ticket ON photos(ticket_id)
)SQL";

// Columns stored as 0/1 that the API returns as JSON booleans.
const QSet<QString>& boolColumns()
{
    static const QSet<QString> s{"done", "is_active", "pinned", "pauses_due", "must_change"};
    return s;
}

QSqlQuery prepare(QSqlDatabase& db, const QString& sql, const QVariantList& binds)
{
    QSqlQuery q(db);
    q.prepare(sql);
    for (const QVariant& v : binds) {
        // A null QString binds as SQL NULL; every text column is NOT NULL DEFAULT ''.
        if (v.typeId() == QMetaType::QString && v.toString().isNull())
            q.addBindValue(QString(""));
        else
            q.addBindValue(v);
    }
    return q;
}

QJsonObject recordToJson(const QSqlQuery& q)
{
    QJsonObject o;
    const QSqlRecord rec = q.record();
    for (int i = 0; i < rec.count(); ++i) {
        const QString name = rec.fieldName(i);
        const QVariant v = q.value(i);
        if (boolColumns().contains(name))
            o[name] = v.toInt() != 0;
        else if (v.typeId() == QMetaType::LongLong || v.typeId() == QMetaType::Int)
            o[name] = v.toLongLong();
        else if (v.typeId() == QMetaType::Double)
            o[name] = v.toDouble();
        else if (v.isNull())
            o[name] = QJsonValue();
        else
            o[name] = v.toString();
    }
    return o;
}

} // namespace

QString Db::now() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODate); }

QString Db::newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

QString Db::normalizeDate(const QString& iso)
{
    if (iso.trimmed().isEmpty())
        return QString();
    QDateTime d = QDateTime::fromString(iso.trimmed(), Qt::ISODate);
    if (!d.isValid())
        d = QDateTime::fromString(iso.trimmed(), Qt::ISODateWithMs);
    if (!d.isValid())
        return QString();
    return d.toUTC().toString(Qt::ISODate);
}

QString Db::digits(const QString& s)
{
    QString out;
    for (const QChar c : s)
        if (c.isDigit()) out += c;
    return out;
}

// The key clients are matched on: digits only, without "00" / "+216".
// "+216 20 123 456", "0021620123456" and "20123456" are the same client.
QString Db::phoneKey(const QString& s)
{
    QString d = digits(s);
    if (d.startsWith("00")) d = d.mid(2);
    if (d.size() > 8 && d.startsWith("216")) d = d.mid(3);
    return d;
}

bool Db::open(const QString& path, QString* error)
{
    m_path = path;
    m_db = QSqlDatabase::addDatabase("QSQLITE", "fixly");
    m_db.setDatabaseName(path);
    m_db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
    if (!m_db.open()) {
        if (error) *error = m_db.lastError().text();
        return false;
    }
    QSqlQuery q(m_db);
    if (!q.exec("PRAGMA journal_mode=WAL") || !q.exec("PRAGMA foreign_keys=OFF")) {
        if (error) *error = q.lastError().text();
        return false;
    }
    return true;
}

bool Db::exec(const QString& sql, const QVariantList& binds, QString* error)
{
    QSqlQuery q = prepare(m_db, sql, binds);
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        qWarning("SQL error: %s | %s", qPrintable(q.lastError().text()), qPrintable(sql.left(160)));
        return false;
    }
    return true;
}

QJsonArray Db::rows(const QString& sql, const QVariantList& binds)
{
    QJsonArray out;
    QSqlQuery q = prepare(m_db, sql, binds);
    if (!q.exec()) {
        qWarning("SQL error: %s | %s", qPrintable(q.lastError().text()), qPrintable(sql.left(160)));
        return out;
    }
    while (q.next())
        out.append(recordToJson(q));
    return out;
}

QJsonObject Db::row(const QString& sql, const QVariantList& binds, bool* found)
{
    QSqlQuery q = prepare(m_db, sql, binds);
    const bool ok = q.exec() && q.next();
    if (found) *found = ok;
    return ok ? recordToJson(q) : QJsonObject();
}

QVariant Db::value(const QString& sql, const QVariantList& binds, const QVariant& fallback)
{
    QSqlQuery q = prepare(m_db, sql, binds);
    if (q.exec() && q.next())
        return q.value(0);
    return fallback;
}

QString Db::setting(const QString& key, const QString& fallback)
{
    return value("SELECT value FROM settings WHERE key = ?", {key}, fallback).toString();
}

void Db::setSetting(const QString& key, const QString& value)
{
    exec("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
         {key, value});
}

QJsonObject Db::settings()
{
    QJsonObject o;
    for (const QJsonValue& v : rows("SELECT key, value FROM settings"))
        o[v.toObject().value("key").toString()] = v.toObject().value("value").toString();
    return o;
}

QString Db::nextTicketNumber()
{
    const int next = value("SELECT value FROM meta WHERE key = 'next_number'", {}, 1001).toInt();
    exec("INSERT INTO meta (key, value) VALUES ('next_number', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
         {QString::number(next + 1)});
    return setting("ticket_prefix", "R-") + QString::number(next);
}

void Db::history(const QString& ticketId, const QString& actor, const QString& action, const QString& details,
                 const QString& note)
{
    exec("INSERT INTO history (ticket_id, at, actor, action, details, note) VALUES (?, ?, ?, ?, ?, ?)",
         {ticketId, now(), actor, action, details, note.trimmed()});
}

bool Db::createSchema(QString* error)
{
    for (const QString& stmt : QString::fromLatin1(kSchema).split(';', Qt::SkipEmptyParts)) {
        if (stmt.trimmed().isEmpty()) continue;
        if (!exec(stmt, {}, error))
            return false;
    }
    return true;
}

// The 1.0 server stored clients/tickets/repairs with a sync change log.
// Its tables are renamed with a legacy_ prefix (nothing is deleted) and the
// user accounts move over with their password hashes.
bool Db::upgradeLegacy(QString* error)
{
    const bool legacy = value("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='change_log'").toInt() > 0;
    if (!legacy)
        return true;
    for (const char* t : {"users", "sessions", "clients", "tickets", "repairs", "history", "change_log"}) {
        if (value("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name=?", {QString(t)}).toInt() == 0)
            continue;
        if (!exec(QString("ALTER TABLE %1 RENAME TO legacy_%1").arg(t), {}, error))
            return false;
    }
    // Indexes keep their names after a rename; drop them so the new schema can reuse them.
    for (const char* i : {"idx_history_ticket", "idx_repairs_ticket", "idx_tickets_client", "idx_changelog_seq"})
        exec(QString("DROP INDEX IF EXISTS %1").arg(i));
    if (!createSchema(error))
        return false;
    return exec("INSERT INTO users (id, username, password_hash, role, display_name, is_active, must_change, created_at) "
                "SELECT uuid, username, password_hash, role, display_name, is_active, 0, created_at FROM legacy_users",
                {}, error);
}

bool Db::migrate(const QString& adminUser, const QString& adminPass, QString* error, QString* notice)
{
    if (!upgradeLegacy(error))
        return false;
    if (!createSchema(error))
        return false;
    exec("INSERT INTO meta (key, value) VALUES ('schema_version', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
         {QString::number(SchemaVersion)});
    upgradeColumns();
    seedDefaults();

    // One-time changes for shops that started on 2.0.0.
    runOnce("2.1_repaired_stage", [this]() {
        exec("UPDATE stages SET name = 'Repaired' WHERE key = 'ready' AND name = 'Ready for Pickup'");
    });
    runOnce("2.1_a4_paper", [this]() { setSetting("paper", "a4"); });

    // Offline: one local owner, no password. A database copied from
    // fixly-server keeps its users; the first active administrator is used.
    if (value("SELECT COUNT(*) FROM users WHERE is_active = 1").toInt() == 0) {
        QString name = adminUser.trimmed();
        if (name.isEmpty()) name = "owner";
        if (!exec("INSERT INTO users (id, username, password_hash, role, display_name, is_active, must_change, created_at) "
                  "VALUES (?, ?, '', 'Admin', ?, 1, 0, ?)",
                  {newId(), name.toLower().remove(' '), name, now()}, error))
            return false;
    }
    Q_UNUSED(adminPass)
    Q_UNUSED(notice)
    // Expired sessions are useless; keep the table small.
    exec("DELETE FROM sessions WHERE refresh_expires_at < ?", {now()});
    return true;
}

// Columns added after 2.0.0. ALTER TABLE ADD COLUMN keeps existing rows.
void Db::upgradeColumns()
{
    auto hasColumn = [this](const char* table, const char* column) {
        return value(QString("SELECT COUNT(*) FROM pragma_table_info('%1') WHERE name = ?").arg(table), {column}).toInt() > 0;
    };
    if (!hasColumn("history", "note"))
        exec("ALTER TABLE history ADD COLUMN note TEXT NOT NULL DEFAULT ''");
    // 2.3: calling the client about a finished repair.
    for (const char* c : {"contact_status", "contacted_at", "pickup_at", "call_again_at"})
        if (!hasColumn("tickets", c))
            exec(QString("ALTER TABLE tickets ADD COLUMN %1 TEXT NOT NULL DEFAULT ''").arg(c));
    // 2.3: things that happened once (e.g. paid in POSBox) and per-user read state of notifications.
    exec("CREATE TABLE IF NOT EXISTS notice_log (id INTEGER PRIMARY KEY AUTOINCREMENT, kind TEXT NOT NULL, "
         "ticket_id TEXT NOT NULL DEFAULT '', title TEXT NOT NULL DEFAULT '', subtitle TEXT NOT NULL DEFAULT '', created_at TEXT NOT NULL)");
    exec("CREATE TABLE IF NOT EXISTS notice_reads (username TEXT NOT NULL, key TEXT NOT NULL, read_at TEXT NOT NULL DEFAULT '', "
         "dismissed INTEGER NOT NULL DEFAULT 0, PRIMARY KEY (username, key))");
}

void Db::runOnce(const QString& flag, const std::function<void()>& change)
{
    if (value("SELECT COUNT(*) FROM meta WHERE key = ?", {"done_" + flag}).toInt() > 0)
        return;
    change();
    exec("INSERT INTO meta (key, value) VALUES (?, ?)", {"done_" + flag, now()});
}

void Db::seedDefaults()
{
    if (value("SELECT COUNT(*) FROM stages").toInt() == 0) {
        struct S { const char* key; const char* name; const char* tone; const char* kind; int pauses; };
        const S stages[] = {
            {"queue", "In Queue", "neutral", "queue", 0},
            {"progress", "In Progress", "blue", "active", 0},
            {"parts", "Waiting for Parts", "amber", "waiting", 1},
            {"client", "Waiting for Client", "purple", "waiting", 1},
            {"ready", "Repaired", "green", "ready", 0},
            {"unrepairable", "Unrepairable", "red", "cancelled", 0},
        };
        int pos = 0;
        for (const S& s : stages)
            exec("INSERT INTO stages (key, name, tone, kind, position, pauses_due) VALUES (?, ?, ?, ?, ?, ?)",
                 {s.key, s.name, s.tone, s.kind, pos++, s.pauses});
    }
    if (value("SELECT COUNT(*) FROM categories").toInt() == 0) {
        struct C { const char* key; const char* name; const char* icon; int pinned; };
        const C cats[] = {
            {"phone", "Phone", "phone", 1},
            {"laptop", "Laptop", "laptop", 1},
            {"desktop", "Desktop PC", "desktop", 1},
            {"console", "Console", "console", 1},
            {"board", "Circuit board", "board", 1},
            {"speaker", "Speaker", "speaker", 1},
            {"tablet", "Tablet", "tablet", 0},
            {"controller", "Controller", "gamepad", 0},
            {"tv", "TV / Monitor", "tv", 0},
            {"headphones", "Headphones", "headphones", 0},
            {"amplifier", "Amplifier / Audio", "amplifier", 0},
            {"watch", "Watch", "watch", 0},
            {"camera", "Camera", "camera", 0},
            {"printer", "Printer", "printer", 0},
            {"power", "Power supply / Charger", "power", 0},
            {"network", "Router / Network", "router", 0},
            {"appliance", "Home appliance", "appliance", 0},
            {"drone", "Drone / RC", "drone", 0},
            {"other", "Other electronics", "chip", 0},
        };
        int pos = 0;
        for (const C& c : cats)
            exec("INSERT INTO categories (key, name, icon, position, pinned) VALUES (?, ?, ?, ?, ?)",
                 {c.key, c.name, c.icon, pos++, c.pinned});
    }
    if (value("SELECT COUNT(*) FROM templates").toInt() == 0) {
        const char* names[] = {"Diagnostic", "Screen replacement", "Battery replacement", "Charging port",
                               "Cleaning and thermal paste", "Operating system install", "Data recovery",
                               "Board repair (soldering)", "Speaker / audio repair", "Power supply repair"};
        int pos = 0;
        for (const char* n : names)
            exec("INSERT INTO templates (id, name, price, category, position) VALUES (?, ?, 0, '', ?)",
                 {newId(), n, pos++});
    }
    const QList<QPair<QString, QString>> defaults = {
        {"shop_name", "My repair shop"}, {"shop_address", ""}, {"shop_phone", ""},
        {"shop_footer", "Please keep this ticket to collect your device."},
        {"currency", "TND"}, {"currency_decimals", "3"}, {"ticket_prefix", "R-"},
        {"require_phone", "1"}, {"advance_threshold", "100"}, {"warranty_days", "90"},
        {"print_on_receive", "1"}, {"tech_own_only", "0"}, {"paper", "a4"},
        {"backup_interval_hours", "24"}, {"backup_keep", "14"},
    };
    for (const auto& d : defaults)
        exec("INSERT OR IGNORE INTO settings (key, value) VALUES (?, ?)", {d.first, d.second});
}
