#ifndef FIXLY_APP_H
#define FIXLY_APP_H

#include "Api.h"

#include <QColor>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

// Shared state after sign-in: the API client, who is signed in, and the
// shop's configuration (stages, device types, templates, users, settings).
// Pages read from here and listen for changes.
class App : public QObject {
    Q_OBJECT
public:
    static App& get();

    Api* api() { return m_api; }

    // ---- who is signed in ----
    QJsonObject me() const { return m_me; }
    QString username() const { return m_me.value("username").toString(); }
    QString displayName() const;
    QString role() const { return m_me.value("role").toString(); }
    bool isAdmin() const { return role() == "Admin"; }

    // ---- shop configuration ----
    void loadBootstrap(QObject* context, std::function<void(bool ok, QString error)> done);
    QJsonArray stages() const { return m_stages; }
    QJsonArray categories() const { return m_categories; }
    QJsonArray templates() const { return m_templates; }
    QJsonArray users() const { return m_users; }
    QString setting(const QString& key, const QString& fallback = {}) const;
    bool flag(const QString& key) const { return setting(key) == "1"; }

    QJsonObject stage(const QString& key) const;
    QString stageName(const QString& key) const;
    QString stageTone(const QString& key) const;
    QString stageKind(const QString& key) const;
    QJsonObject category(const QString& key) const;
    QString categoryName(const QString& key) const;
    QString categoryIcon(const QString& key) const;
    QString userName(const QString& username) const;   // display name for a username

    // Is this open ticket late? (due date passed, stage doesn't pause the clock)
    bool isOverdue(const QJsonObject& ticket) const;

signals:
    void configChanged();
    void changed(const QString& entity, const QString& id, const QString& actor, const QString& summary);

private:
    App();
    void applyBootstrap(const QJsonObject& o);

    Api* m_api;
    QJsonObject m_me;
    QJsonArray m_stages, m_categories, m_templates, m_users;
    QJsonObject m_settings;
};

namespace Fmt {
QString money(double v, bool withCurrency = true);
QString phone(const QString& raw);
QDateTime local(const QString& isoUtc);
QString when(const QString& isoUtc);          // Today 14:20 / Yesterday 09:10 / Sun 08/11 / 08/11/2025
QString day(const QString& isoUtc);           // 08/11/2026
QString due(const QJsonObject& ticket);       // Today 17:00 / Late · 04/11 / Closed / —
QString ago(const QString& isoUtc);           // 12 min / 3 h / Yesterday
QString utc(const QDateTime& local);
QString initials(const QString& name);
} // namespace Fmt

// Tone names ("blue", "green"...) to the theme's text and background colors.
namespace Tones {
QColor fg(const QString& tone);
QColor bg(const QString& tone);
QStringList all();
QString label(const QString& tone);
} // namespace Tones

#endif
