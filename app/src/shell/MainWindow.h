#ifndef FIXLY_MAINWINDOW_H
#define FIXLY_MAINWINDOW_H

#include <QJsonObject>
#include <QList>
#include <QMainWindow>

class QButtonGroup;
class QLabel;
class QPushButton;
class QStackedWidget;
class NoticePanel;
class Page;
class TicketPage;

// Proposal A: POSBox Settings-style sidebar on the left, pages on the right.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    static MainWindow* instance();

    void go(int index);
    void openTicket(const QString& id);
    void openClient(const QString& id);
    void openDevice(const QString& id);
    void newTicket(const QJsonObject& prefill);
    void back();

    void showAppearance();

signals:
    void rebuildRequested();   // theme or text size changed

protected:
    void resizeEvent(QResizeEvent* e) override;

private:
    enum PageIndex { Tickets, Board, Archive, Clients, Devices, Reports, Settings, Ticket };

    QWidget* buildSidebar();
    void showPage(int index);
    void setOnline(bool online);
    void updateConnection();
    void placeBanner();

    QStackedWidget* m_stack;
    QButtonGroup* m_nav;
    QList<Page*> m_pages;
    TicketPage* m_ticketPage;
    QPushButton* m_ticketsButton;
    QLabel* m_badge;
    QPushButton* m_bell = nullptr;
    QLabel* m_bellBadge = nullptr;
    NoticePanel* m_noticePanel = nullptr;
    void openNotices();
    QLabel* m_dot;
    QLabel* m_connection;
    QLabel* m_banner;
    QWidget* m_content;
    QList<int> m_history;
};

#endif
