#ifndef FIXLY_CLIENTSPAGE_H
#define FIXLY_CLIENTSPAGE_H

#include "Page.h"

class QFrame;
class QLineEdit;
class QListView;
class QStandardItemModel;
class QVBoxLayout;
class Segment;

// Client list and profile: devices, visits, money, notes, recent tickets.
class ClientsPage : public Page {
    Q_OBJECT
public:
    explicit ClientsPage(QWidget* parent = nullptr);
    void reload() override;
    void select(const QString& id);

private:
    void loadProfile(const QString& id);
    void renderProfile(const QJsonObject& data);
    void clearProfile(const QString& message);

    QLineEdit* m_search;
    Segment* m_filter;
    QListView* m_list;
    QStandardItemModel* m_model;
    QFrame* m_profile;
    QVBoxLayout* m_profileLayout;
    QWidget* m_profileBody = nullptr;
    QString m_selected;
    int m_request = 0;
    int m_profileRequest = 0;
};

#endif
