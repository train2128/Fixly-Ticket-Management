#include "Notices.h"

#include "App.h"

#include <QDateTime>

Notices& Notices::get()
{
    static Notices* n = new Notices;
    return *n;
}

Notices::Notices()
{
    m_poll.setInterval(60 * 1000);
    connect(&m_poll, &QTimer::timeout, this, &Notices::load);
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(700);
    connect(&m_debounce, &QTimer::timeout, this, &Notices::load);
    connect(&App::get(), &App::changed, this, [this](const QString& entity) {
        if (entity == "ticket" || entity == "settings") refresh();
    });
}

void Notices::start()
{
    m_running = true;
    m_first = true;
    m_known.clear();
    m_items = {};
    m_unread = 0;
    m_poll.start();
    load();
}

void Notices::stop()
{
    m_running = false;
    m_poll.stop();
    m_debounce.stop();
}

void Notices::refresh()
{
    if (m_running) m_debounce.start();
}

void Notices::load()
{
    if (!m_running) return;
    App::get().api()->get("/api/v2/notifications", {}, this, [this](const Reply& r) {
        if (!r.ok() || !m_running) return;
        m_items = r.json.value("items").toArray();
        m_unread = r.json.value("unread").toInt();
        QList<QJsonObject> fresh;
        QJsonArray mine;
        for (int i = 0; i < m_items.size(); ++i) {
            QJsonObject n = m_items[i].toObject();
            const QString key = n.value("key").toString();
            if (n.value("type").toString() == "picked_up" && !n.value("read").toBool()
                && m_ownPickups.remove(n.value("ticket_id").toString())) {
                n["read"] = true;            // done on this computer: no pop-up, no badge
                m_items[i] = n;
                mine.append(key);
                --m_unread;
            } else if (!m_known.contains(key) && !n.value("read").toBool()) {
                fresh << n;
            }
            m_known.insert(key);
        }
        if (!mine.isEmpty())
            App::get().api()->post("/api/v2/notifications/read", QJsonObject{{"keys", mine}}, this, [](const Reply&) {});
        const bool first = m_first;
        m_first = false;
        emit updated();
        if (!fresh.isEmpty()) emit arrived(fresh, first);
    });
}

void Notices::markAllRead()
{
    QJsonArray keys;
    for (const QJsonValue& v : std::as_const(m_items)) {
        QJsonObject n = v.toObject();
        if (!n.value("read").toBool()) keys.append(n.value("key").toString());
    }
    if (keys.isEmpty()) return;
    m_unread = 0;
    emit updated();
    App::get().api()->post("/api/v2/notifications/read", QJsonObject{{"keys", keys}}, this, [this](const Reply&) { load(); });
}

void Notices::dismiss(const QString& key)
{
    QJsonArray kept;
    for (const QJsonValue& v : std::as_const(m_items))
        if (v.toObject().value("key").toString() != key) kept.append(v);
    m_items = kept;
    emit updated();
    App::get().api()->post("/api/v2/notifications/dismiss", QJsonObject{{"keys", QJsonArray{key}}}, this, [this](const Reply&) { load(); });
}

// ---------------------------------------------------------------------------

namespace {

QString modelOf(const QJsonObject& n)
{
    const QString m = n.value("model").toString().trimmed();
    return m.isEmpty() ? App::get().categoryName(n.value("category").toString()) : m;
}

QString firstName(const QJsonObject& n)
{
    const QString c = n.value("client_name").toString().trimmed();
    return c.isEmpty() ? QStringLiteral("the client") : c;
}

// "in 45 min", "in 1 h 20 min", "in 3 h"
QString inTime(const QString& isoUtc)
{
    const qint64 s = QDateTime::currentDateTime().secsTo(Fmt::local(isoUtc));
    if (s < 60) return QStringLiteral("now");
    const qint64 m = s / 60;
    if (m < 60) return QString("in %1 min").arg(m);
    if (m % 60 == 0 || m >= 180) return QString("in %1 h").arg((m + 30) / 60);
    return QString("in %1 h %2 min").arg(m / 60).arg(m % 60);
}

QString days(const QString& isoUtc)
{
    const qint64 d = Fmt::local(isoUtc).daysTo(QDateTime::currentDateTime());
    return d <= 1 ? QStringLiteral("1 day") : QString("%1 days").arg(d);
}

QString withPhone(const QString& text, const QJsonObject& n)
{
    const QString phone = n.value("client_phone").toString();
    return phone.isEmpty() ? text : text + "  ·  " + Fmt::phone(phone);
}

} // namespace

QString Notices::title(const QJsonObject& n)
{
    const QString type = n.value("type").toString();
    const QString number = n.value("number").toString();
    if (type == "overdue") return number + " is late";
    if (type == "due_soon") return number + " is due " + inTime(n.value("at").toString());
    if (type == "call") return "Call " + firstName(n);
    if (type == "call_again")
        return n.value("contact_status").toString() == "will_come" ? firstName(n) + " didn't come yet" : "Call " + firstName(n) + " again";
    if (type == "stale") return modelOf(n) + " waiting " + days(n.value("stage_since").toString()) + " for pickup";
    return n.value("title").toString();
}

QString Notices::subtitle(const QJsonObject& n)
{
    const QString type = n.value("type").toString();
    const QString who = modelOf(n) + " · " + n.value("client_name").toString();
    if (type == "overdue") return who + " · was due " + Fmt::when(n.value("due_at").toString());
    if (type == "due_soon") return who + " · ready by " + Fmt::when(n.value("due_at").toString()).toLower();
    if (type == "call") return withPhone(modelOf(n) + " · " + n.value("stage_name").toString(), n);
    if (type == "call_again") {
        if (n.value("contact_status").toString() == "will_come")
            return withPhone("Said " + Fmt::when(n.value("pickup_at").toString()).toLower() + " · call again", n);
        return withPhone("No answer last time", n);
    }
    if (type == "stale") return withPhone(n.value("number").toString() + " · " + n.value("client_name").toString(), n);
    return n.value("subtitle").toString();
}

QString Notices::tone(const QJsonObject& n)
{
    const QString type = n.value("type").toString();
    if (type == "overdue" || type == "call_again") return "red";
    if (type == "due_soon" || type == "call") return "amber";
    if (type == "posbox_paid" || type == "picked_up") return "green";
    if (type == "stale") return "purple";
    return "blue";
}

QString Notices::icon(const QJsonObject& n)
{
    const QString type = n.value("type").toString();
    if (type == "overdue") return "alert";
    if (type == "due_soon") return "clock";
    if (type == "call" || type == "call_again") return "phonecall";
    if (type == "stale") return "box";
    if (type == "posbox_paid") return "receipt";
    if (type == "picked_up") return "check";
    return "bell";
}
