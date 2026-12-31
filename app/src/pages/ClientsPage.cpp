#include "ClientsPage.h"

#include "App.h"
#include "LineIcons.h"
#include "SmallDialogs.h"
#include "Widgets.h"

#include <QJsonArray>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QStandardItemModel>

ClientsPage::ClientsPage(QWidget* parent) : Page(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);
    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Clients", "pageTitle"));
    titles->addWidget(W::role("Everyone who has trusted you with a device", "pageSub"));
    header->addLayout(titles, 1);
    root->addLayout(header);

    auto* bar = W::row(10);
    m_search = W::search("Search name, phone, email or tax ID…");
    bar->addWidget(m_search, 1);
    m_filter = new Segment({"All", "With open jobs", "Companies"});
    bar->addWidget(m_filter);
    QPushButton* add = W::button("New Client", "add", "plus");
    bar->addWidget(add);
    root->addLayout(bar);

    auto* main = W::row(14);
    QFrame* listCard = W::card(8, 0);
    m_model = new QStandardItemModel(this);
    m_list = new QListView;
    m_list->setProperty("uiList", true);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new ClientDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->viewport()->setAutoFillBackground(false);
    W::cardLayout(listCard)->addWidget(m_list);
    main->addWidget(listCard, 1);

    m_profile = W::card(0, 0);
    m_profile->setFixedWidth(W::px(440));
    m_profileLayout = W::cardLayout(m_profile);
    main->addWidget(m_profile);
    root->addLayout(main, 1);
    clearProfile("Select a client");

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(250);
    connect(m_search, &QLineEdit::textChanged, timer, qOverload<>(&QTimer::start));
    connect(timer, &QTimer::timeout, this, &ClientsPage::reload);
    connect(m_filter, &Segment::changed, this, &ClientsPage::reload);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& i) {
        const QString id = i.data(Qt::UserRole).toJsonObject().value("id").toString();
        if (id.isEmpty() || id == m_selected) return;
        m_selected = id;
        loadProfile(id);
    });
    connect(add, &QPushButton::clicked, this, [this]() {
        Dialogs::editClient(this, {}, [this](const QJsonObject& c) {
            m_selected.clear();
            select(c.value("id").toString());
            Toast::show(this, c.value("name").toString() + " added");
        });
    });
}

void ClientsPage::reload()
{
    static const char* filters[] = {"all", "open", "companies"};
    QUrlQuery q;
    q.addQueryItem("filter", filters[qBound(0, m_filter->current(), 2)]);
    if (!m_search->text().trimmed().isEmpty()) q.addQueryItem("q", m_search->text().trimmed());
    const int request = ++m_request;
    App::get().api()->get("/api/v2/clients", q, this, [this, request](const Reply& r) {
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
        if (!sel.isValid() && m_model->rowCount() > 0 && keep.isEmpty()) sel = m_model->index(0, 0);
        if (sel.isValid()) {
            m_selected.clear();
            m_list->setCurrentIndex(sel);
            m_list->scrollTo(sel);
        } else if (m_model->rowCount() == 0) {
            clearProfile(m_search->text().isEmpty() ? "No clients yet. They're added automatically with new tickets."
                                                    : "No client matches this search.");
        } else if (!keep.isEmpty()) {
            loadProfile(keep);   // selected client isn't in this filtered list
        }
    });
}

void ClientsPage::select(const QString& id)
{
    m_search->blockSignals(true);
    m_search->clear();
    m_search->blockSignals(false);
    m_filter->setCurrent(0);
    m_selected = id;
    loadProfile(id);
    markDirty();
}

void ClientsPage::clearProfile(const QString& message)
{
    W::discard(m_profileBody);
    m_profileBody = new QWidget;
    m_profileBody->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(m_profileBody);
    v->addStretch();
    v->addWidget(W::icon("users", W::mutedColor(), 40), 0, Qt::AlignHCenter);
    auto* l = W::muted(message, 13);
    l->setWordWrap(true);
    l->setAlignment(Qt::AlignCenter);
    v->addWidget(l);
    v->addStretch();
    m_profileLayout->addWidget(m_profileBody);
}

void ClientsPage::loadProfile(const QString& id)
{
    const int request = ++m_profileRequest;
    App::get().api()->get("/api/v2/clients/" + id, {}, this, [this, request](const Reply& r) {
        if (request != m_profileRequest) return;
        if (!r.ok()) { clearProfile(r.error()); return; }
        renderProfile(r.json);
    });
}

void ClientsPage::renderProfile(const QJsonObject& data)
{
    const QJsonObject c = data.value("client").toObject();
    W::discard(m_profileBody);
    auto* content = new QWidget;
    auto* v = new QVBoxLayout(content);
    v->setContentsMargins(16, 16, 16, 16);
    v->setSpacing(8);

    auto* head = W::row(12);
    head->addWidget(W::avatar(c.value("name").toString(), 56));
    auto* n = W::column(1);
    auto* name = W::text(c.value("name").toString(), 18, 700);
    name->setWordWrap(true);
    n->addWidget(name);
    QStringList contact;
    if (!c.value("phone").toString().isEmpty()) contact << Fmt::phone(c.value("phone").toString());
    if (!c.value("email").toString().isEmpty()) contact << c.value("email").toString();
    auto* sub = W::muted(contact.isEmpty() ? QString("No contact details") : contact.join(" · "), 12);
    sub->setTextInteractionFlags(Qt::TextSelectableByMouse);
    n->addWidget(sub);
    if (!c.value("tax_id").toString().isEmpty()) n->addWidget(W::muted("Tax ID " + c.value("tax_id").toString(), 12));
    head->addLayout(n, 1);
    QPushButton* edit = W::round("edit", QColor(), "Edit client");
    head->addWidget(edit);
    v->addLayout(head);

    auto* stats = W::row(8);
    auto stat = [&](const QString& value, const QString& label) {
        auto* f = new QFrame;
        f->setObjectName("modalGroup");
        auto* fv = new QVBoxLayout(f);
        fv->setContentsMargins(10, 8, 10, 8);
        fv->setSpacing(0);
        fv->addWidget(W::text(value, 16, 800));
        fv->addWidget(W::muted(label, 11));
        stats->addWidget(f, 1);
    };
    stat(QString::number(c.value("visit_count").toInt()), "Visits");
    stat(QString::number(data.value("devices").toArray().size()), "Devices");
    stat(Fmt::money(c.value("total_paid").toDouble(), false), "Paid · " + App::get().setting("currency", "TND"));
    v->addLayout(stats);

    const QJsonArray devices = data.value("devices").toArray();
    if (!devices.isEmpty()) {
        v->addSpacing(4);
        v->addWidget(W::role("DEVICES", "cap"));
        for (const QJsonValue& dv : devices) {
            const QJsonObject d = dv.toObject();
            auto* b = new Clickable;
            b->setToolTip("See this device's history");
            auto* h = new QHBoxLayout(b);
            h->setContentsMargins(4, 4, 4, 4);
            h->setSpacing(10);
            h->addWidget(W::deviceTile(d.value("category").toString(), W::px(32)));
            auto* col = W::column(0);
            col->addWidget(W::text(d.value("model").toString().isEmpty() ? App::get().categoryName(d.value("category").toString())
                                                                         : d.value("model").toString(), 13, 600));
            col->addWidget(W::muted(d.value("serial").toString().isEmpty() ? QString("No serial") : d.value("serial").toString(), 11));
            h->addLayout(col, 1);
            const QString open = d.value("open_status").toString();
            if (!open.isEmpty())
                h->addWidget(new Pill(App::get().stageName(open), App::get().stageTone(open), true, 11));
            else if (!d.value("last_closed").toString().isEmpty())
                h->addWidget(W::muted("Picked up " + Fmt::day(d.value("last_closed").toString()).left(5), 12));
            connect(b, &Clickable::clicked, this, [id = d.value("id").toString()]() { Nav::openDevice(id); });
            v->addWidget(b);
        }
    }

    const QJsonArray tickets = data.value("tickets").toArray();
    if (!tickets.isEmpty()) {
        v->addSpacing(4);
        v->addWidget(W::role("TICKETS", "cap"));
        int shown = 0;
        for (const QJsonValue& tv : tickets) {
            if (++shown > 8) break;
            const QJsonObject t = tv.toObject();
            auto* b = new Clickable;
            b->setToolTip("Open this ticket");
            auto* h = new QHBoxLayout(b);
            h->setContentsMargins(6, 4, 6, 4);
            h->setSpacing(8);
            h->addWidget(W::text(t.value("number").toString(), 12, 600));
            auto* what = W::muted(t.value("model").toString() + (t.value("problem").toString().isEmpty() ? "" : " · " + t.value("problem").toString()), 12);
            what->setMinimumWidth(10);
            h->addWidget(what, 1);
            const bool closed = !t.value("closed_at").toString().isEmpty();
            h->addWidget(closed ? static_cast<QWidget*>(W::muted(Fmt::day(t.value("received_at").toString()), 11))
                                : static_cast<QWidget*>(new Pill(App::get().stageName(t.value("status").toString()),
                                                                 App::get().stageTone(t.value("status").toString()), true, 10)));
            connect(b, &Clickable::clicked, this, [id = t.value("id").toString()]() { Nav::openTicket(id); });
            v->addWidget(b);
        }
    }

    if (!c.value("notes").toString().isEmpty()) {
        v->addSpacing(4);
        v->addWidget(W::role("NOTES", "cap"));
        auto* notes = W::text(c.value("notes").toString(), 13);
        notes->setWordWrap(true);
        v->addWidget(notes);
    }
    v->addStretch();

    m_profileBody = new QWidget;
    m_profileBody->setAttribute(Qt::WA_TranslucentBackground);
    auto* outer = new QVBoxLayout(m_profileBody);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(W::scroll(content), 1);
    auto* acts = W::row(8);
    acts->setContentsMargins(16, 0, 16, 16);
    if (App::get().isAdmin()) {
        QPushButton* del = W::round("trash", QColor(), "Delete client");
        acts->addWidget(del);
        connect(del, &QPushButton::clicked, this, [this, c]() {
            if (!Dialogs::confirm(this, "Delete client?", QString("%1 disappears from the client list. Their old tickets stay.")
                                                              .arg(c.value("name").toString())))
                return;
            App::get().api()->del("/api/v2/clients/" + c.value("id").toString(), this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                m_selected.clear();
                reload();
            });
        });
    }
    QPushButton* newTicket = W::button("New Ticket", "add", "plus");
    acts->addWidget(newTicket, 1);
    outer->addLayout(acts);
    m_profileLayout->addWidget(m_profileBody);

    connect(edit, &QPushButton::clicked, this, [this, c]() {
        Dialogs::editClient(this, c, [this](const QJsonObject&) {
            reload();
            loadProfile(m_selected);
        });
    });
    connect(newTicket, &QPushButton::clicked, this, [c]() {
        Nav::newTicket(QJsonObject{{"client", QJsonObject{{"id", c.value("id")}, {"name", c.value("name")}, {"phone", c.value("phone")}}}});
    });
}
