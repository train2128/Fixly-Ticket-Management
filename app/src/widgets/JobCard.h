#ifndef FIXLY_JOBCARD_H
#define FIXLY_JOBCARD_H

#include <QFrame>
#include <QJsonObject>

class QVBoxLayout;

// The panel beside the ticket list: device, client, dates, repairs and money
// of the selected ticket, with print / edit / open.
class JobCard : public QFrame {
public:
    explicit JobCard(QWidget* parent = nullptr);
    void showTicket(const QJsonObject& summary);   // shows at once, then loads the details
    void clear();
    QString ticketId() const { return m_id; }
    // Archive: the print button prints the repair report instead of the tag.
    void setReportPrinting(bool on) { m_reportPrinting = on; }

private:
    void render(const QJsonObject& ticket, bool full);

    QVBoxLayout* m_layout;
    QWidget* m_body = nullptr;
    QString m_id;
    int m_request = 0;
    bool m_reportPrinting = false;
};

#endif
