#include "DevicesPage.h"

#include "App.h"
#include "LineIcons.h"
#include "Printing.h"
#include "Widgets.h"

#include <QJsonArray>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QStandardItemModel>

DevicesPage::DevicesPage(QWidget* parent) : Page(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);
    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Devices", "pageTitle"));
    titles->addWidget(W::role("Every repair a device has had, found by serial, model, client or phone", "pageSub"));
    header->addLayout(titles, 1);
    root->addLayout(header);

    m_search = W::search("Scan or type a serial, model, client name or phone…");
    root->addWidget(m_search);

    auto* main = W::row(14);
    QFrame* listCard = W::card(8, 0);
    listCard->setFixedWidth(W::px(300));
    m_model = new QStandardItemModel(this);
    m_list = new QListView;
    m_list->setProperty("uiList", true);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new DeviceDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->viewport()->setAutoFillBackground(false);
    W::cardLayout(listCard)->addWidget(m_list);
    main->addWidget(listCard);

    m_detail = new QFrame;
    m_detail->setAttribute(Qt::WA_TranslucentBackground);
    m_detailLayout = new QVBoxLayout(m_detail);
    m_detailLayout->setContentsMargins(0, 0, 0, 0);
    main->addWidget(m_detail, 1);
    root->addLayout(main, 1);
    showEmpty("Search for a device, or pick one from the list.");

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(300);
    connect(m_search, &QLineEdit::textChanged, timer, qOverload<>(&QTimer::start));
    connect(timer, &QTimer::timeout, this, &DevicesPage::reload);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& i) {
        const QString id = i.data(Qt::UserRole).toJsonObject().value("id").toString();
        if (id.isEmpty() || id == m_selected) return;
        m_selected = id;
        loadDevice(id);
    });
}

void DevicesPage::reload()
{
    QUrlQuery q;
    if (!m_search->text().trimmed().isEmpty()) q.addQueryItem("q", m_search->text().trimmed());
    const int request = ++m_request;
    App::get().api()->get("/api/v2/devices", q, this, [this, request](const Reply& r) {
        if (request != m_request || !r.ok()) return;
        const QString keep = m_selected;
        m_model->clear();
        QModelIndex sel;
        for (const QJsonValue& v : r.json.value("items").toArray()) {
            auto* item = new QStandardItem;
            item->setData(v.toObject(), Qt::UserRole);
            m_model->appendRow(item);
            if (v.toObject().value("id").toString() == keep) sel = item->index();
        }
        if (m_model->rowCount() == 0) {
            if (keep.isEmpty())
                showEmpty(m_search->text().isEmpty() ? "No devices yet. They're added with each new ticket." : "No device matches this search.");
            return;
        }
        if (!sel.isValid() && !m_search->text().trimmed().isEmpty()) sel = m_model->index(0, 0);
        if (sel.isValid()) {
            m_list->blockSignals(false);
            if (sel.data(Qt::UserRole).toJsonObject().value("id").toString() != keep) m_selected.clear();
            m_list->setCurrentIndex(sel);
            if (!m_selected.isEmpty()) loadDevice(m_selected);
        } else if (!keep.isEmpty()) {
            loadDevice(keep);
        }
    });
}

void DevicesPage::openDevice(const QString& id)
{
    m_search->blockSignals(true);
    m_search->clear();
    m_search->blockSignals(false);
    m_selected = id;
    loadDevice(id);
    markDirty();
}

void DevicesPage::showEmpty(const QString& message)
{
    W::discard(m_detailBody);
    m_detailBody = W::card(16, 8);
    QVBoxLayout* v = W::cardLayout(static_cast<QFrame*>(m_detailBody));
    v->addStretch();
    v->addWidget(W::icon("search", W::mutedColor(), 40), 0, Qt::AlignHCenter);
    auto* l = W::muted(message, 13);
    l->setAlignment(Qt::AlignCenter);
    v->addWidget(l);
    v->addStretch();
    m_detailLayout->addWidget(m_detailBody);
}

void DevicesPage::loadDevice(const QString& id)
{
    const int request = ++m_detailRequest;
    App::get().api()->get("/api/v2/devices/" + id, {}, this, [this, request](const Reply& r) {
        if (request != m_detailRequest) return;
        if (!r.ok()) { showEmpty(r.error()); return; }
        render(r.json);
    });
}

void DevicesPage::render(const QJsonObject& data)
{
    m_data = data;
    const QJsonObject d = data.value("device").toObject();
    const QJsonObject c = data.value("client").toObject();
    const QJsonArray tickets = data.value("tickets").toArray();
    W::discard(m_detailBody);
    m_detailBody = new QWidget;
    m_detailBody->setAttribute(Qt::WA_TranslucentBackground);
    auto* h = new QHBoxLayout(m_detailBody);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(14);

    QFrame* card = W::card(16, 8);
    card->setFixedWidth(W::px(330));
    QVBoxLayout* v = W::cardLayout(card);
    v->addWidget(W::deviceTile(d.value("category").toString(), W::px(64)), 0, Qt::AlignHCenter);
    auto* name = W::text(d.value("model").toString().isEmpty() ? App::get().categoryName(d.value("category").toString())
                                                               : d.value("model").toString(), 18, 700);
    name->setAlignment(Qt::AlignCenter);
    name->setWordWrap(true);
    v->addWidget(name);
    auto* sn = W::muted(d.value("serial").toString().isEmpty() ? App::get().categoryName(d.value("category").toString())
                                                               : "Serial " + d.value("serial").toString(), 12);
    sn->setAlignment(Qt::AlignCenter);
    sn->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(sn);
    v->addSpacing(4);
    v->addWidget(W::hline());
    QLabel* val;
    v->addWidget(W::factRow("Owner", &val));
    val->setText(c.value("name").toString().isEmpty() ? QString("—") : c.value("name").toString());
    v->addWidget(W::factRow("Phone", &val));
    val->setText(Fmt::phone(c.value("phone").toString()).isEmpty() ? QString("—") : Fmt::phone(c.value("phone").toString()));
    double spent = 0;
    QString first;
    for (const QJsonValue& tv : tickets) {
        spent += tv.toObject().value("paid").toDouble();
        first = tv.toObject().value("received_at").toString();
    }
    v->addWidget(W::factRow("First seen", &val));
    val->setText(first.isEmpty() ? QString("—") : Fmt::day(first));
    v->addWidget(W::factRow("Visits", &val));
    val->setText(QString::number(tickets.size()));
    v->addWidget(W::factRow("Total paid", &val));
    val->setText(Fmt::money(spent));

    // Warranty from the most recent closed repair.
    for (const QJsonValue& tv : tickets) {
        const QJsonObject t = tv.toObject();
        const QDateTime closed = Fmt::local(t.value("closed_at").toString());
        if (!closed.isValid()) continue;
        const int days = t.value("warranty_days").toInt();
        if (days <= 0) break;
        const QDateTime until = closed.addDays(days);
        const bool active = until > QDateTime::currentDateTime();
        auto* strip = new QFrame;
        strip->setObjectName("modalStrip");
        if (!active) strip->setStyleSheet(QString("QFrame#modalStrip{background-color:%1;}").arg(Tones::bg("neutral").name()));
        auto* sh = new QHBoxLayout(strip);
        sh->setContentsMargins(12, 10, 12, 10);
        sh->setSpacing(8);
        sh->addWidget(W::icon(active ? "check" : "clock", Tones::fg(active ? "green" : "neutral"), 16));
        auto* st = W::text(active ? QString("%1 is still under warranty (until %2).").arg(t.value("number").toString(), until.toString("dd/MM/yyyy"))
                                  : QString("Last warranty (%1) ended %2.").arg(t.value("number").toString(), until.toString("dd/MM/yyyy")), 12, 500);
        st->setWordWrap(true);
        sh->addWidget(st, 1);
        v->addSpacing(6);
        v->addWidget(strip);
        break;
    }
    v->addStretch();
    QPushButton* print = W::quiet("Print history", "printer");
    QPushButton* again = W::button("Receive this device again", "add", "plus");
    v->addWidget(print);
    v->addWidget(again);
    h->addWidget(card);

    QFrame* hist = W::card(16, 10);
    QVBoxLayout* hv = W::cardLayout(hist);
    hv->addWidget(W::text("Repair history", 14, 700));
    auto* listContent = new QWidget;
    auto* list = new QVBoxLayout(listContent);
    list->setContentsMargins(0, 0, 6, 0);
    list->setSpacing(10);
    for (const QJsonValue& tv : tickets) {
        const QJsonObject t = tv.toObject();
        auto* r = W::row(12);
        const QString tone = App::get().stageTone(t.value("status").toString());
        auto* dot = new QLabel;
        dot->setFixedSize(30, 30);
        dot->setAlignment(Qt::AlignCenter);
        dot->setPixmap(LineIcons::pixmap("wrench", Tones::fg("blue"), 15));
        dot->setStyleSheet(QString("background-color:%1;border-radius:15px;").arg(Tones::bg("blue").name()));
        r->addWidget(dot, 0, Qt::AlignTop);
        auto* box = new Clickable;
        box->setObjectName("modalGroup");
        box->setToolTip("Open this ticket");
        auto* bv = new QVBoxLayout(box);
        bv->setContentsMargins(14, 10, 14, 10);
        bv->setSpacing(3);
        auto* top = W::row(8);
        auto* title = W::text(t.value("problem").toString().isEmpty() ? App::get().categoryName(t.value("category").toString())
                                                                      : t.value("problem").toString(), 14, 700);
        title->setMinimumWidth(10);
        top->addWidget(title, 1);
        top->addWidget(W::muted(t.value("number").toString(), 11));
        top->addWidget(W::text(Fmt::money(t.value("total").toDouble()), 13, 700));
        bv->addLayout(top);
        QStringList items;
        for (const QJsonValue& l : t.value("lines").toArray()) items << l.toObject().value("description").toString();
        if (!items.isEmpty()) {
            auto* it = W::muted(items.join(" · "), 12);
            it->setWordWrap(true);
            bv->addWidget(it);
        }
        auto* bottom = W::row(8);
        bottom->addWidget(W::muted(Fmt::day(t.value("received_at").toString()) +
                                   (t.value("technician").toString().isEmpty() ? QString() : " · " + App::get().userName(t.value("technician").toString())), 11));
        bottom->addStretch();
        const bool closed = !t.value("closed_at").toString().isEmpty();
        bottom->addWidget(new Pill(closed ? QString("Picked up %1").arg(Fmt::day(t.value("closed_at").toString()).left(5))
                                          : App::get().stageName(t.value("status").toString()),
                                   closed ? QString("green") : tone, false, 10));
        bv->addLayout(bottom);
        connect(box, &Clickable::clicked, this, [id = t.value("id").toString()]() { Nav::openTicket(id); });
        r->addWidget(box, 1);
        list->addLayout(r);
    }
    list->addStretch();
    hv->addWidget(W::scroll(listContent), 1);
    h->addWidget(hist, 1);
    m_detailLayout->addWidget(m_detailBody);

    connect(print, &QPushButton::clicked, this, [this]() { Printing::deviceHistory(this, m_data); });
    connect(again, &QPushButton::clicked, this, [d, c]() {
        Nav::newTicket(QJsonObject{{"client", c.isEmpty() ? QJsonObject() : QJsonObject{{"id", c.value("id")}, {"name", c.value("name")}, {"phone", c.value("phone")}}},
                                   {"device", d}});
    });
}
