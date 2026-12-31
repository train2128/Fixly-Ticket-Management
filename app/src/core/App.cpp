#include "App.h"

#include "Prefixes.h"
#include "StyleManager.h"

#include <QLocale>

QString AppConstants::CURRENCY = QStringLiteral("TND");

App& App::get()
{
    static App* app = new App;
    return *app;
}

App::App() : m_api(new Api(this))
{
    connect(m_api, &Api::liveEvent, this, [this](const QJsonObject& ev) {
        if (ev.value("type").toString() != "change")
            return;
        const QString entity = ev.value("entity").toString();
        if (entity == "settings")
            loadBootstrap(this, [](bool, QString) {});
        emit changed(entity, ev.value("id").toString(), ev.value("actor").toString(), ev.value("summary").toString());
    });
}

QString App::displayName() const
{
    const QString d = m_me.value("display_name").toString();
    return d.isEmpty() ? username() : d;
}

void App::loadBootstrap(QObject* context, std::function<void(bool, QString)> done)
{
    m_api->get("/api/v2/bootstrap", {}, context, [this, done](const Reply& r) {
        if (!r.ok()) {
            done(false, r.error());
            return;
        }
        applyBootstrap(r.json);
        done(true, QString());
    });
}

void App::applyBootstrap(const QJsonObject& o)
{
    m_me = o.value("user").toObject();
    m_stages = o.value("stages").toArray();
    m_categories = o.value("categories").toArray();
    m_templates = o.value("templates").toArray();
    m_users = o.value("users").toArray();
    m_settings = o.value("settings").toObject();
    AppConstants::CURRENCY = setting("currency", "TND");
    emit configChanged();
}

QString App::setting(const QString& key, const QString& fallback) const
{
    const QString v = m_settings.value(key).toString();
    return m_settings.contains(key) ? v : fallback;
}

QJsonObject App::stage(const QString& key) const
{
    for (const QJsonValue& v : m_stages)
        if (v.toObject().value("key").toString() == key)
            return v.toObject();
    return {};
}

QString App::stageName(const QString& key) const
{
    const QString n = stage(key).value("name").toString();
    return n.isEmpty() ? key : n;
}

QString App::stageTone(const QString& key) const
{
    const QString t = stage(key).value("tone").toString();
    return t.isEmpty() ? QString("neutral") : t;
}

QString App::stageKind(const QString& key) const { return stage(key).value("kind").toString(); }

QJsonObject App::category(const QString& key) const
{
    for (const QJsonValue& v : m_categories)
        if (v.toObject().value("key").toString() == key)
            return v.toObject();
    return {};
}

QString App::categoryName(const QString& key) const
{
    const QString n = category(key).value("name").toString();
    return n.isEmpty() ? QStringLiteral("Other electronics") : n;
}

QString App::categoryIcon(const QString& key) const
{
    const QString i = category(key).value("icon").toString();
    return i.isEmpty() ? QStringLiteral("chip") : i;
}

QString App::userName(const QString& username) const
{
    for (const QJsonValue& v : m_users) {
        const QJsonObject u = v.toObject();
        if (u.value("username").toString().compare(username, Qt::CaseInsensitive) == 0) {
            const QString d = u.value("display_name").toString();
            return d.isEmpty() ? username : d;
        }
    }
    return username;
}

bool App::isOverdue(const QJsonObject& t) const
{
    if (!t.value("closed_at").toString().isEmpty() || t.value("due_at").toString().isEmpty())
        return false;
    const QJsonObject s = stage(t.value("status").toString());
    const QString kind = s.value("kind").toString();
    if (s.value("pauses_due").toBool() || kind == "ready" || kind == "cancelled")
        return false;
    return Fmt::local(t.value("due_at").toString()) < QDateTime::currentDateTime();
}

// ---------------------------------------------------------------------------

namespace Fmt {

QString money(double v, bool withCurrency)
{
    const int decimals = App::get().setting("currency_decimals", "3").toInt();
    const QString n = QString::number(v, 'f', qBound(0, decimals, 3));
    return withCurrency ? n + ' ' + App::get().setting("currency", "TND") : n;
}

QString phone(const QString& raw)
{
    QString d;
    for (const QChar c : raw)
        if (c.isDigit()) d += c;
    if (d.startsWith("00")) d = d.mid(2);
    QString prefix;
    if (d.size() > 8 && d.startsWith("216")) { d = d.mid(3); }
    if (d.size() != 8)
        return raw.trimmed();
    return prefix + d.left(2) + ' ' + d.mid(2, 3) + ' ' + d.mid(5);
}

QDateTime local(const QString& isoUtc)
{
    if (isoUtc.isEmpty()) return {};
    QDateTime d = QDateTime::fromString(isoUtc, Qt::ISODate);
    if (!d.isValid()) d = QDateTime::fromString(isoUtc, Qt::ISODateWithMs);
    return d.toLocalTime();
}

QString utc(const QDateTime& local)
{
    return local.isValid() ? local.toUTC().toString(Qt::ISODate) : QString();
}

QString when(const QString& isoUtc)
{
    const QDateTime d = local(isoUtc);
    if (!d.isValid()) return QStringLiteral("—");
    const QDate today = QDate::currentDate();
    const QString time = d.toString("HH:mm");
    if (d.date() == today) return "Today " + time;
    if (d.date() == today.addDays(-1)) return "Yesterday " + time;
    if (d.date() == today.addDays(1)) return "Tomorrow " + time;
    if (qAbs(d.date().daysTo(today)) < 7) return QLocale(QLocale::English).toString(d.date(), "ddd") + d.toString(" dd/MM");
    return d.toString("dd/MM/yyyy");
}

QString day(const QString& isoUtc)
{
    const QDateTime d = local(isoUtc);
    return d.isValid() ? d.toString("dd/MM/yyyy") : QStringLiteral("—");
}

QString due(const QJsonObject& t)
{
    if (!t.value("closed_at").toString().isEmpty())
        return "Closed " + day(t.value("closed_at").toString()).left(5);
    const QString due = t.value("due_at").toString();
    if (due.isEmpty()) return QStringLiteral("When it's fixed");
    if (App::get().isOverdue(t)) return "Late · " + local(due).toString("dd/MM");
    const QDateTime d = local(due);
    if (d.time() == QTime(0, 0) || d.time() == QTime(23, 59)) {
        const QDate today = QDate::currentDate();
        if (d.date() == today) return QStringLiteral("Today");
        if (d.date() == today.addDays(1)) return QStringLiteral("Tomorrow");
        return QLocale(QLocale::English).toString(d.date(), "ddd dd/MM");
    }
    return when(due);
}

QString ago(const QString& isoUtc)
{
    const QDateTime d = local(isoUtc);
    if (!d.isValid()) return {};
    const qint64 s = d.secsTo(QDateTime::currentDateTime());
    if (s < 60) return QStringLiteral("just now");
    if (s < 3600) return QString("%1 min ago").arg(s / 60);
    if (s < 86400 && d.date() == QDate::currentDate()) return QString("%1 h ago").arg(s / 3600);
    return when(isoUtc);
}

QString initials(const QString& name)
{
    const QStringList parts = name.split(' ', Qt::SkipEmptyParts);
    if (parts.isEmpty()) return QStringLiteral("?");
    QString r = parts.first().left(1);
    if (parts.size() > 1) r += parts.last().left(1);
    return r.toUpper();
}

} // namespace Fmt

namespace Tones {

static bool light() { return StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light; }

QColor fg(const QString& t)
{
    const bool l = light();
    if (t == "blue")   return l ? QColor("#2F6DB5") : QColor("#6CB0F5");
    if (t == "green")  return l ? QColor("#1E8E3E") : QColor("#2ECC71");
    if (t == "red")    return l ? QColor("#C0392B") : QColor("#F0604F");
    if (t == "amber")  return l ? QColor("#A8720E") : QColor("#F2B23E");
    if (t == "purple") return l ? QColor("#7A4FC0") : QColor("#B99AF0");
    if (t == "teal")   return l ? QColor("#167C80") : QColor("#4FD1C5");
    return l ? QColor("#6E6049") : QColor("#AEB8C6");
}

QColor bg(const QString& t)
{
    const bool l = light();
    if (t == "blue")   return l ? QColor("#DCE6F2") : QColor("#24344C");
    if (t == "green")  return l ? QColor("#DCEBD8") : QColor("#1B3A2F");
    if (t == "red")    return l ? QColor("#F5D9CF") : QColor("#43282C");
    if (t == "amber")  return l ? QColor("#F4E4BE") : QColor("#3F3524");
    if (t == "purple") return l ? QColor("#E8DDF3") : QColor("#33294A");
    if (t == "teal")   return l ? QColor("#D3EDEB") : QColor("#1C3A3B");
    return l ? QColor("#EFE3CC") : QColor("#2F3A4D");
}

QStringList all() { return {"neutral", "blue", "teal", "green", "amber", "purple", "red"}; }

QString label(const QString& t)
{
    if (t == "neutral") return QStringLiteral("Grey");
    return t.left(1).toUpper() + t.mid(1);
}

} // namespace Tones
