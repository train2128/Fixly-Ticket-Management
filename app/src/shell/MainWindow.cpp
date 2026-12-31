#include "MainWindow.h"
#include "NoticePanel.h"
#include "Notices.h"
#include "Sound.h"

#include "Animations.h"
#include "App.h"
#include "ArchivePage.h"
#include "BoardPage.h"
#include "ClientsPage.h"
#include "DevicesPage.h"
#include "LineIcons.h"
#include "NewTicketDialog.h"
#include "ReportsPage.h"
#include "SettingsPage.h"
#include "SmallDialogs.h"
#include "TicketPage.h"
#include "TicketsPage.h"
#include "Widgets.h"

#include <QButtonGroup>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QStackedWidget>

namespace {
MainWindow* g_window = nullptr;
}

namespace Nav {
void openTicket(const QString& id) { if (g_window) g_window->openTicket(id); }
void openClient(const QString& id) { if (g_window) g_window->openClient(id); }
void openDevice(const QString& id) { if (g_window) g_window->openDevice(id); }
void newTicket(const QJsonObject& prefill) { if (g_window) g_window->newTicket(prefill); }
void back() { if (g_window) g_window->back(); }
QWidget* window() { return g_window; }
}

MainWindow* MainWindow::instance() { return g_window; }

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    g_window = this;
    setWindowTitle(QString("Fixly - Ticket Management · %1").arg(App::get().setting("shop_name", "Repair desk")));
    setWindowIcon(QIcon(":/icons/icon_colored.png"));
    setMinimumSize(1100, 640);
    resize(1360, 820);

    auto* central = new QWidget;
    auto* root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(buildSidebar());

    m_content = new QWidget;
    auto* contentLayout = new QVBoxLayout(m_content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    m_stack = new QStackedWidget;
    contentLayout->addWidget(m_stack);
    root->addWidget(m_content, 1);
    setCentralWidget(central);

    auto* tickets = new TicketsPage;
    m_pages = {tickets, new BoardPage, new ArchivePage, new ClientsPage, new DevicesPage, new ReportsPage, new SettingsPage};
    m_ticketPage = new TicketPage;
    for (Page* p : m_pages) m_stack->addWidget(p);
    m_stack->addWidget(m_ticketPage);

    connect(tickets, &TicketsPage::openCountChanged, this, [this](int n) {
        m_badge->setText(QString::number(n));
        m_badge->setVisible(n > 0);
    });

    // The offline banner floats over the top of the page.
    m_banner = new QLabel(m_content);
    m_banner->setAlignment(Qt::AlignCenter);
    m_banner->hide();

    Api* api = App::get().api();
    connect(api, &Api::onlineChanged, this, &MainWindow::setOnline);
    connect(api, &Api::reconnected, this, [this]() {
        for (Page* p : m_pages) p->markDirty();
        m_ticketPage->markDirty();
        Toast::show(this, "Back online", "Everything is up to date.", "green", "check");
    });
    connect(&App::get(), &App::changed, this, [this](const QString& entity, const QString&, const QString& actor, const QString& summary) {
        for (Page* p : m_pages) p->markDirty();
        if (entity == "ticket") m_ticketPage->markDirty();
        if (!summary.isEmpty() && actor != App::get().displayName())
            Toast::show(this, summary, "Just now", "blue", "refresh");
    });
    connect(&App::get(), &App::configChanged, this, [this]() {
        setWindowTitle(QString("Fixly - Ticket Management · %1").arg(App::get().setting("shop_name", "Repair desk")));
    });

    // Notifications: the badge, and a toast for each new one.
    Notices& notices = Notices::get();
    connect(&notices, &Notices::updated, this, [this]() {
        const int n = Notices::get().unread();
        m_bellBadge->setText(n > 99 ? QString("99+") : QString::number(n));
        m_bellBadge->setVisible(n > 0);
    });
    connect(&notices, &Notices::arrived, this, [this](const QList<QJsonObject>& fresh, bool first) {
        Sound::notify();
        if (first || fresh.size() > 3) {
            Toast::action(this, fresh.size() == 1 ? QString("1 thing needs your attention") : QString("%1 things need your attention").arg(fresh.size()),
                          "Click to see them", "amber", "bell", [this]() { openNotices(); });
            return;
        }
        for (const QJsonObject& n : fresh) {
            const QString ticket = n.value("ticket_id").toString();
            Toast::action(this, Notices::title(n), Notices::subtitle(n), Notices::tone(n), Notices::icon(n),
                          [ticket]() { if (!ticket.isEmpty()) Nav::openTicket(ticket); });
        }
    });
    notices.start();

    api->startLive();
    updateConnection();
    showPage(Tickets);
}

void MainWindow::openNotices()
{
    if (!m_noticePanel) m_noticePanel = new NoticePanel(this);
    m_noticePanel->popup(m_bell->mapToGlobal(QPoint(m_bell->width() + 10, -6)));
}

MainWindow::~MainWindow()
{
    Notices::get().stop();
    if (g_window == this) g_window = nullptr;
}

QWidget* MainWindow::buildSidebar()
{
    auto* side = new QFrame;
    side->setObjectName("settingsSidebar");
    side->setFixedWidth(208);
    auto* v = new QVBoxLayout(side);
    v->setContentsMargins(12, 16, 12, 14);
    v->setSpacing(3);

    auto* brand = W::row(9);
    auto* logo = new QLabel;
    QPixmap px(":/icons/icon_colored.png");
    px = px.scaled(QSize(34, 34) * 3, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    px.setDevicePixelRatio(3);
    logo->setPixmap(px);
    logo->setFixedSize(34, 34);
    brand->addWidget(logo);
    auto* names = W::column(0);
    auto* title = W::row(5);
    title->addWidget(W::role("Fixly", "brand"));
    title->addWidget(W::muted(QString("v%1").arg(FIXLY_VERSION), 9), 0, Qt::AlignBottom);
    title->addStretch();
    names->addLayout(title);
    names->addWidget(W::muted("Ticket Management", 9));
    brand->addLayout(names, 1);
    // The bell: everything that needs attention, from every page.
    auto* bellBox = new QWidget;
    bellBox->setFixedSize(40, 38);
    m_bell = new QPushButton(bellBox);
    m_bell->setCursor(Qt::PointingHandCursor);
    m_bell->setToolTip("Notifications");
    m_bell->setIcon(LineIcons::icon("bell", W::textColor(), 18));
    m_bell->setIconSize(QSize(18, 18));
    m_bell->setGeometry(0, 3, 34, 34);
    m_bell->setStyleSheet("QPushButton{border-radius:17px;padding:0;min-width:34px;max-width:34px;min-height:34px;max-height:34px;}");
    m_bellBadge = new QLabel(bellBox);
    m_bellBadge->setAlignment(Qt::AlignCenter);
    m_bellBadge->setGeometry(21, 0, 19, 17);
    m_bellBadge->setStyleSheet("background-color:#E74C3C;color:white;border-radius:8px;font-size:10px;font-weight:bold;border:none;");
    m_bellBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_bellBadge->hide();
    brand->addWidget(bellBox, 0, Qt::AlignVCenter);
    connect(m_bell, &QPushButton::clicked, this, &MainWindow::openNotices);
    v->addLayout(brand);
    v->addSpacing(14);

    m_nav = new QButtonGroup(this);
    m_nav->setExclusive(true);
    auto item = [&](const QString& text, const QString& icon, int index) {
        auto* b = new QPushButton(text);
        b->setObjectName("settingsNavItem");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setIcon(LineIcons::navIcon(icon, W::textColor(), W::accentColor(), 16));
        b->setIconSize(QSize(16, 16));
        m_nav->addButton(b, index);
        v->addWidget(b);
        return b;
    };
    v->addWidget(W::role("WORK", "cap"));
    m_ticketsButton = item("Tickets", "receipt", Tickets);
    auto* badgeLayout = new QHBoxLayout(m_ticketsButton);
    badgeLayout->setContentsMargins(0, 0, 8, 0);
    badgeLayout->addStretch();
    m_badge = new QLabel;
    m_badge->setObjectName("kpiPill");
    m_badge->setStyleSheet("QLabel#kpiPill{padding:0 8px;min-height:18px;max-height:18px;border-radius:9px;font-size:11px;}");
    m_badge->hide();
    badgeLayout->addWidget(m_badge);
    item("Board", "grid", Board);
    item("Archive", "box", Archive);
    item("Clients", "users", Clients);
    item("Devices", "search", Devices);
    v->addSpacing(10);
    v->addWidget(W::role("SHOP", "cap"));
    item("Statistics", "chart", Reports);
    item("Settings", "store", Settings);
    v->addStretch();

    auto* status = W::row(7);
    status->addSpacing(4);
    m_dot = new QLabel;
    m_dot->setFixedSize(8, 8);
    status->addWidget(m_dot);
    m_connection = W::muted(QString(), 11);
    status->addWidget(m_connection, 1);
    v->addLayout(status);
    v->addSpacing(8);
    v->addWidget(W::hline());
    v->addSpacing(8);

    auto* user = W::row(8);
    auto* who = new Clickable;
    auto* whoLayout = new QHBoxLayout(who);
    whoLayout->setContentsMargins(4, 3, 4, 3);
    whoLayout->setSpacing(8);
    whoLayout->addWidget(W::avatar(App::get().displayName(), 32));
    auto* un = W::column(0);
    un->addWidget(W::text(App::get().displayName(), 12, 600));
    un->addWidget(W::muted("On this computer", 11));
    whoLayout->addLayout(un, 1);
    who->setToolTip("Your name and appearance");
    user->addWidget(who, 1);
    v->addLayout(user);

    connect(who, &Clickable::clicked, this, [this, who]() {
        QMenu menu(this);
        menu.addAction(LineIcons::icon("edit", W::textColor(), 16), "Change my name", [this]() {
            if (Dialogs::changeMyName(this)) Toast::show(this, "Name changed", "New history lines use it.");
        });
        menu.addAction(LineIcons::icon("palette", W::textColor(), 16), "Appearance", [this]() {
            showPage(Settings);
            static_cast<SettingsPage*>(m_pages[Settings])->showAppearance();
        });
        menu.exec(who->mapToGlobal(QPoint(0, -menu.sizeHint().height() - 4)));
    });
    connect(m_nav, &QButtonGroup::idClicked, this, [this](int id) {
        m_history.clear();
        showPage(id);
    });
    return side;
}

void MainWindow::showPage(int index)
{
    if (QAbstractButton* b = m_nav->button(index)) b->setChecked(true);
    Animations::switchPage(m_stack, index);
}

void MainWindow::go(int index)
{
    m_history.clear();
    showPage(index);
}

void MainWindow::openTicket(const QString& id)
{
    if (id.isEmpty()) return;
    if (m_stack->currentIndex() != Ticket)
        m_history.append(m_stack->currentIndex());
    m_ticketPage->open(id);
    const int from = m_history.isEmpty() ? Tickets : m_history.last();
    if (QAbstractButton* b = m_nav->button(from)) b->setChecked(true);
    Animations::switchPage(m_stack, Ticket);
}

void MainWindow::openClient(const QString& id)
{
    static_cast<ClientsPage*>(m_pages[Clients])->select(id);
    m_history.clear();
    showPage(Clients);
}

void MainWindow::openDevice(const QString& id)
{
    static_cast<DevicesPage*>(m_pages[Devices])->openDevice(id);
    m_history.clear();
    showPage(Devices);
}

void MainWindow::newTicket(const QJsonObject& prefill)
{
    NewTicketDialog d(prefill, this);
    if (d.exec() != QDialog::Accepted) return;
    const QJsonObject t = d.created();
    for (Page* p : m_pages) p->markDirty();
    static_cast<TicketsPage*>(m_pages[Tickets])->selectWhenLoaded(t.value("id").toString());
    Toast::show(this, QString("%1 created").arg(t.value("number").toString()),
                QString("%1 · %2").arg(t.value("model").toString(), t.value("client_name").toString()));
    if (m_stack->currentIndex() != Tickets && m_stack->currentIndex() != Board)
        go(Tickets);
}

void MainWindow::showAppearance()
{
    go(Settings);
    static_cast<SettingsPage*>(m_pages[Settings])->showAppearance();
}

void MainWindow::back()
{
    const int to = m_history.isEmpty() ? Tickets : m_history.takeLast();
    showPage(to);
}

void MainWindow::setOnline(bool online)
{
    updateConnection();
    if (online) {
        m_banner->hide();
        return;
    }
    m_banner->setText("The server can't be reached. You're seeing the last loaded data and changes are paused. Retrying…");
    m_banner->setStyleSheet(QString("QLabel{background-color:%1;color:%2;border:1px solid %2;border-radius:19px;padding:8px 18px;font-weight:bold;}")
                                .arg(Tones::bg("amber").name(), Tones::fg("amber").name()));
    placeBanner();
    m_banner->show();
    m_banner->raise();
}

void MainWindow::updateConnection()
{
    Api* api = App::get().api();
    const bool online = api->online();
    m_dot->setStyleSheet(QString("background-color:%1;border-radius:4px;").arg(Tones::fg(online ? "green" : "red").name()));
    m_connection->setText(online ? QString("Saved on this computer") : QString("The database can't be opened"));
    m_connection->setToolTip(api->databasePath());
}

void MainWindow::placeBanner()
{
    const int w = qMin(m_content->width() - 48, 820);
    m_banner->setFixedWidth(w);
    m_banner->adjustSize();
    m_banner->move((m_content->width() - w) / 2, 12);
}

void MainWindow::resizeEvent(QResizeEvent* e)
{
    QMainWindow::resizeEvent(e);
    if (m_banner->isVisible()) placeBanner();
}
