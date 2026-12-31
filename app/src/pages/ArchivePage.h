#ifndef FIXLY_ARCHIVEPAGE_H
#define FIXLY_ARCHIVEPAGE_H

#include "Page.h"

#include <QJsonArray>

class JobCard;
class QLabel;
class QLineEdit;
class QListView;
class QStandardItemModel;
class Segment;

// Repairs that were picked up. Search them, reopen them, print their report.
class ArchivePage : public Page {
    Q_OBJECT
public:
    explicit ArchivePage(QWidget* parent = nullptr);
    void reload() override;

private:
    void fill();

    QLineEdit* m_search;
    Segment* m_filter;
    QLabel* m_count;
    QListView* m_list;
    QStandardItemModel* m_model;
    QLabel* m_empty;
    JobCard* m_card;
    QJsonArray m_items;
    int m_request = 0;
};

#endif
