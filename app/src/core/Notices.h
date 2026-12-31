#ifndef FIXLY_NOTICES_H
#define FIXLY_NOTICES_H

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>

// What needs attention (from /api/v2/notifications): late and soon-due
// repairs, clients to call or call again, devices waiting for pickup, and
// repairs paid in POSBox. Polled every minute and after every ticket change.
class Notices : public QObject {
    Q_OBJECT
public:
    static Notices& get();

    void start();                 // after signing in
    void stop();
    void refresh();               // soon (debounced)
    QJsonArray items() const { return m_items; }
    int unread() const { return m_unread; }
    void markAllRead();
    void dismiss(const QString& key);
    // This computer just picked the ticket up: its "picked up" notice is
    // already known here, so it's marked read instead of popping up.
    void ownPickup(const QString& ticketId) { m_ownPickups.insert(ticketId); }

    // Text and look of one notification.
    static QString title(const QJsonObject& n);
    static QString subtitle(const QJsonObject& n);
    static QString tone(const QJsonObject& n);
    static QString icon(const QJsonObject& n);

signals:
    void updated();
    // New unread notifications since the last check. On the first check after
    // signing in, `firstLoad` is true and `fresh` holds everything unread.
    void arrived(const QList<QJsonObject>& fresh, bool firstLoad);

private:
    Notices();
    void load();

    QTimer m_poll;
    QTimer m_debounce;
    QJsonArray m_items;
    int m_unread = 0;
    QSet<QString> m_known;
    QSet<QString> m_ownPickups;
    bool m_first = true;
    bool m_running = false;
};

#endif
