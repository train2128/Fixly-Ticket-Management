#include "ArchivePage.h"

#include "App.h"
#include "JobCard.h"
#include "Widgets.h"

#include <QLabel>
#include <QListView>
#include <QStandardItemModel>

ArchivePage::ArchivePage(QWidget* parent) : Page(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);
    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Archive", "pageTitle"));
    titles->addWidget(W::role("Repairs that were picked up. Print their report any time.", "pageSub"));
    header->addLayout(titles, 1);
    m_count = W::kpi("0 archived");
    header->addWidget(m_count, 0, Qt::AlignVCenter);
    root->addLayout(header);

    auto* bar = W::row(10);
    m_search = W::search("Search client, phone, device, serial or ticket number…");
    bar->addWidget(m_search, 1);
    m_filter = new Segment({"All", "Repaired", "Unrepairable"});
    bar->addWidget(m_filter);
    root->addLayout(bar);

    auto* main = W::row(14);
    QFrame* listCard = W::card(8, 0);
    m_model = new QStandardItemModel(this);
    m_list = new QListView;
    m_list->setProperty("uiList", true);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new TicketDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->viewport()->setAutoFillBackground(false);
    W::cardLayout(listCard)->addWidget(m_list, 1);
    m_empty = W::muted(QString(), 13);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->hide();
    W::cardLayout(listCard)->addWidget(m_empty, 1);
    main->addWidget(listCard, 1);
    m_card = new JobCard;
    m_card->setReportPrinting(true);
    main->addWidget(m_card);
    root->addLayout(main, 1);

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(250);
    connect(m_search, &QLineEdit::textChanged, timer, qOverload<>(&QTimer::start));
    connect(timer, &QTimer::timeout, this, &ArchivePage::reload);
    connect(m_filter, &Segment::changed, this, &ArchivePage::fill);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& i) {
        const QJsonObject t = i.data(Qt::UserRole).toJsonObject();
        if (t.isEmpty()) m_card->clear();
        else m_card->showTicket(t);
    });
    connect(m_list, &QListView::doubleClicked, this, [](const QModelIndex& i) {
        Nav::openTicket(i.data(Qt::UserRole).toJsonObject().value("id").toString());
    });
}

void ArchivePage::reload()
{
    QUrlQuery q;
    q.addQueryItem("view", "archive");
    q.addQueryItem("limit", "2000");
    if (!m_search->text().trimmed().isEmpty()) q.addQueryItem("q", m_search->text().trimmed());
    const int request = ++m_request;
    App::get().api()->get("/api/v2/tickets", q, this, [this, request](const Reply& r) {
        if (request != m_request || !r.ok()) return;
        m_items = r.json.value("items").toArray();
        fill();
    });
}

void ArchivePage::fill()
{
    const QString keep = m_list->currentIndex().data(Qt::UserRole).toJsonObject().value("id").toString();
    m_model->clear();
    QModelIndex select;
    int shown = 0;
    for (const QJsonValue& v : std::as_const(m_items)) {
        const QJsonObject t = v.toObject();
        const QString kind = App::get().stageKind(t.value("status").toString());
        if (m_filter->current() == 1 && kind == "cancelled") continue;
        if (m_filter->current() == 2 && kind != "cancelled") continue;
        auto* item = new QStandardItem;
        item->setData(t, Qt::UserRole);
        m_model->appendRow(item);
        ++shown;
        if (t.value("id").toString() == keep) select = item->index();
    }
    m_count->setText(QString("%1 archived").arg(m_items.size()));
    m_list->setVisible(shown > 0);
    m_empty->setVisible(shown == 0);
    if (shown == 0) {
        m_empty->setText(m_search->text().trimmed().isEmpty() ? "Nothing archived yet. Tickets land here once the client picks the device up."
                                                              : "Nothing in the archive matches this search.");
        m_card->clear();
        return;
    }
    if (!select.isValid()) select = m_model->index(0, 0);
    m_list->setCurrentIndex(select);
}
