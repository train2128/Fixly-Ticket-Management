#ifndef FIXLY_TICKETSPAGE_H
#define FIXLY_TICKETSPAGE_H

#include "Page.h"

#include <QHash>
#include <QJsonArray>

class JobCard;
class QLabel;
class QListView;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class Segment;

// Proposal A: ticket list on the left, the selected ticket's job card on the right.
class TicketsPage : public Page {
    Q_OBJECT
public:
    explicit TicketsPage(QWidget* parent = nullptr);
    void reload() override;
    void selectWhenLoaded(const QString& id);

signals:
    void openCountChanged(int count);

private:
    void loadStats();
    void fill(const QJsonArray& items);
    void selectedChanged();
    void flash(const QString& id);
    QString currentId() const;

    QLabel* m_open;
    QLabel* m_ready;
    QLabel* m_overdue;
    QJsonArray m_attention;
    QLineEdit* m_search;
    Segment* m_view;
    QListView* m_list;
    QStandardItemModel* m_model;
    QLabel* m_empty;
    JobCard* m_card;
    QString m_pendingSelect;
    QString m_pendingFlash;   // a ticket another computer just changed
    int m_request = 0;
};

#endif
