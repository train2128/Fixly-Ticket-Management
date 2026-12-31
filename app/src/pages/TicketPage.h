#ifndef FIXLY_TICKETPAGE_H
#define FIXLY_TICKETPAGE_H

#include "Page.h"

#include <QJsonObject>

class QVBoxLayout;

// One ticket on a full page: stage tracker, client and device, repairs and
// prices, photos, payments, and the full history with notes.
class TicketPage : public Page {
    Q_OBJECT
public:
    explicit TicketPage(QWidget* parent = nullptr);
    void open(const QString& id);
    void reload() override;
    QString ticketId() const { return m_id; }

private:
    void render(const QJsonObject& t);
    void apply(const QJsonObject& updated);   // render a server answer
    QWidget* buildHeader(const QJsonObject& t);
    QWidget* buildContact(const QJsonObject& t);   // "call the client" state of a finished repair   // nullptr when the link is off or has nothing to say
    QWidget* buildFacts(const QJsonObject& t);
    QWidget* buildRepairs(const QJsonObject& t);
    QWidget* buildHistory(const QJsonObject& t);
    void addPhoto();
    void setStatus(const QString& key);
    QString stageOfKind(const QString& kind) const;

    QVBoxLayout* m_root;
    QWidget* m_body = nullptr;
    QString m_id;
    QJsonObject m_ticket;
    int m_request = 0;
};

#endif
