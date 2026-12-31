#include "TicketsPage.h"

#include "App.h"
#include "JobCard.h"
#include "LineIcons.h"
#include "Widgets.h"

#include <QDate>
#include <QJsonArray>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QPushButton>
#include <QStandardItemModel>
#include <QPointer>
#include <QVariantAnimation>

namespace {
QUrlQuery dayRange()
{
    const QDateTime start(QDate::currentDate(), QTime(0, 0));
    QUrlQuery q;
    q.addQueryItem("day_start", Fmt::utc(start));
    q.addQueryItem("day_end", Fmt::utc(start.addDays(1)));
    return q;
}
} // namespace

TicketsPage::TicketsPage(QWidget* parent) : Page(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);

    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Tickets", "pageTitle"));
    titles->addWidget(W::role("Everything on the bench right now", "pageSub"));
    header->addLayout(titles, 1);
    m_open = W::kpi("0 open");
    m_ready = W::kpi("0 ready", "kpiPill");
    m_ready->setStyleSheet(QString("QLabel{color:%1;background-color:%2;border:1px solid %1;border-radius:16px;padding:4px 14px;min-height:22px;font-weight:bold;}")
                               .arg(Tones::fg("green").name(), Tones::bg("green").name()));
    m_overdue = W::kpi("0 overdue", "kpiPillRed");
    header->addWidget(m_open, 0, Qt::AlignVCenter);
    header->addWidget(m_ready, 0, Qt::AlignVCenter);
    header->addWidget(m_overdue, 0, Qt::AlignVCenter);

    root->addLayout(header);

    auto* bar = W::row(10);
    m_search = W::search("Search client, phone, device, serial or ticket number…");
    bar->addWidget(m_search, 1);
    m_view = new Segment({"All open", "In repair", "To pick up", "Today"});
    bar->addWidget(m_view);
    QPushButton* add = W::button("New Ticket", "add", "plus");
    add->setShortcut(QKeySequence("Ctrl+N"));
    add->setToolTip("New ticket (Ctrl+N)");
    bar->addWidget(add);
    root->addLayout(bar);

    auto* main = W::row(14);
    QFrame* listCard = W::card(8, 0);
    QVBoxLayout* lv = W::cardLayout(listCard);

    auto* head = new QWidget;
    head->setAttribute(Qt::WA_TranslucentBackground);
    auto* hh = new QHBoxLayout(head);
    hh->setContentsMargins(12 + W::px(36) + 12, 4, 12, 6);
    hh->setSpacing(0);
    auto cap = [](const QString& s) { return W::text(s, 11, 700, W::mutedColor()); };
    hh->addWidget(cap("DEVICE"), 1);
    QLabel* client = cap("CLIENT");
    QLabel* status = cap("STATUS");
    QLabel* due = cap("READY BY");
    client->setFixedWidth(W::px(148));
    status->setFixedWidth(W::px(146));
    due->setFixedWidth(W::px(92));
    hh->addWidget(client);
    hh->addWidget(status);
    hh->addWidget(due);
    lv->addWidget(head);
    lv->addWidget(W::hline());

    m_model = new QStandardItemModel(this);
    m_list = new QListView;
    m_list->setProperty("uiList", true);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new TicketDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->viewport()->setAutoFillBackground(false);
    lv->addWidget(m_list, 1);
    m_empty = W::muted(QString(), 13);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->hide();
    lv->addWidget(m_empty, 1);
    main->addWidget(listCard, 1);

    m_card = new JobCard;
    main->addWidget(m_card);
    root->addLayout(main, 1);

    auto* searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(250);
    connect(m_search, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(searchTimer, &QTimer::timeout, this, &TicketsPage::reload);
    connect(m_view, &Segment::changed, this, &TicketsPage::reload);
    connect(add, &QPushButton::clicked, this, []() { Nav::newTicket(); });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, &TicketsPage::selectedChanged);
    connect(m_list, &QListView::doubleClicked, this, [](const QModelIndex& i) {
        Nav::openTicket(i.data(Qt::UserRole).toJsonObject().value("id").toString());
    });
    connect(m_list, &QListView::activated, this, [](const QModelIndex& i) {
        Nav::openTicket(i.data(Qt::UserRole).toJsonObject().value("id").toString());
    });
    connect(&App::get(), &App::changed, this, [this](const QString& entity, const QString& id) {
        if (entity != "ticket") return;
        if (!id.isEmpty()) m_pendingFlash = id;
        loadStats();   // keeps the sidebar count right on every page
    });
}

void TicketsPage::reload()
{
    loadStats();
    static const char* views[] = {"open", "repair", "pickup", "today"};
    QUrlQuery q = dayRange();
    q.addQueryItem("view", views[qBound(0, m_view->current(), 3)]);
    if (!m_search->text().trimmed().isEmpty())
        q.addQueryItem("q", m_search->text().trimmed());
    const int request = ++m_request;
    App::get().api()->get("/api/v2/tickets", q, this, [this, request](const Reply& r) {
        if (request != m_request) return;
        if (!r.ok()) {
            if (r.status != 0) Toast::error(this, r.error());
            return;
        }
        fill(r.json.value("items").toArray());
    });
}

void TicketsPage::loadStats()
{
    App::get().api()->get("/api/v2/stats", dayRange(), this, [this](const Reply& r) {
        if (!r.ok()) return;
        const int open = r.json.value("open").toInt();
        m_open->setText(QString("%1 open").arg(open));
        m_ready->setText(QString("%1 to pick up").arg(r.json.value("ready").toInt()));
        m_ready->setVisible(r.json.value("ready").toInt() > 0);
        m_overdue->setText(QString("%1 overdue").arg(r.json.value("overdue").toInt()));
        m_overdue->setVisible(r.json.value("overdue").toInt() > 0);
        emit openCountChanged(open);
    });
}

void TicketsPage::fill(const QJsonArray& items)
{
    const QString keep = m_pendingSelect.isEmpty() ? currentId() : m_pendingSelect;
    m_model->clear();
    QModelIndex select;
    for (const QJsonValue& v : items) {
        const QJsonObject t = v.toObject();
        auto* item = new QStandardItem;
        item->setData(t, Qt::UserRole);
        item->setData(0.0, TicketDelegate::FlashRole);
        m_model->appendRow(item);
        if (t.value("id").toString() == keep)
            select = item->index();
    }
    const bool empty = items.isEmpty();
    m_list->setVisible(!empty);
    m_empty->setVisible(empty);
    if (empty) {
        m_empty->setText(!m_search->text().trimmed().isEmpty() ? "Nothing matches this search."
                         : m_view->current() == 0 ? "No open tickets. Press New Ticket when a device comes in."
                         : m_view->current() == 2 ? "Nothing is waiting to be picked up."
                                                  : "Nothing here yet.");
        m_card->clear();
        return;
    }
    if (!select.isValid() && !m_pendingSelect.isEmpty())
        return;   // the new ticket isn't in this view yet; keep waiting
    if (!select.isValid())
        select = m_model->index(0, 0);
    if (select.data(Qt::UserRole).toJsonObject().value("id").toString() == m_pendingSelect)
        m_pendingSelect.clear();
    m_list->setCurrentIndex(select);
    m_list->scrollTo(select);
    if (!m_pendingFlash.isEmpty()) {
        flash(m_pendingFlash);
        m_pendingFlash.clear();
    }
}

QString TicketsPage::currentId() const
{
    return m_list->currentIndex().data(Qt::UserRole).toJsonObject().value("id").toString();
}

void TicketsPage::selectedChanged()
{
    const QJsonObject t = m_list->currentIndex().data(Qt::UserRole).toJsonObject();
    if (t.isEmpty()) m_card->clear();
    else m_card->showTicket(t);
}

void TicketsPage::selectWhenLoaded(const QString& id)
{
    m_pendingSelect = id;
    m_view->setCurrent(0);
    m_search->clear();
    markDirty();
}

void TicketsPage::flash(const QString& id)
{
    for (int i = 0; i < m_model->rowCount(); ++i) {
        QStandardItem* item = m_model->item(i);
        if (item->data(Qt::UserRole).toJsonObject().value("id").toString() != id) continue;
        auto* anim = new QVariantAnimation(this);
        anim->setDuration(1400);
        anim->setStartValue(1.0);
        anim->setEndValue(0.0);
        QPointer<QStandardItemModel> model(m_model);
        const QPersistentModelIndex index(item->index());
        connect(anim, &QVariantAnimation::valueChanged, this, [model, index](const QVariant& v) {
            if (model && index.isValid()) model->setData(index, v.toDouble(), TicketDelegate::FlashRole);
        });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
        return;
    }
}
