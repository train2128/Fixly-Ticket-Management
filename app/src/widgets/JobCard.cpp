#include "JobCard.h"

#include "App.h"
#include "LineIcons.h"
#include "Page.h"
#include "Printing.h"
#include "SmallDialogs.h"
#include "Widgets.h"

#include <QJsonArray>
#include <QLabel>
#include <QPushButton>

JobCard::JobCard(QWidget* parent) : QFrame(parent)
{
    setProperty("uiCard", true);
    setFixedWidth(W::px(372));
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    clear();
}

void JobCard::clear()
{
    m_id.clear();
    ++m_request;
    W::discard(m_body);
    m_body = new QWidget;
    m_body->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(m_body);
    v->addStretch();
    auto* ic = W::icon("receipt", W::mutedColor(), 40);
    v->addWidget(ic, 0, Qt::AlignHCenter);
    auto* t = W::muted("Select a ticket to see its job card", 13);
    t->setAlignment(Qt::AlignCenter);
    v->addWidget(t);
    v->addStretch();
    m_layout->addWidget(m_body);
}

void JobCard::showTicket(const QJsonObject& summary)
{
    const QString id = summary.value("id").toString();
    const bool same = id == m_id;
    m_id = id;
    if (!same) render(summary, false);
    const int request = ++m_request;
    App::get().api()->get("/api/v2/tickets/" + id, {}, this, [this, request](const Reply& r) {
        if (request != m_request || !r.ok()) return;
        render(r.json, true);
    });
}

void JobCard::render(const QJsonObject& t, bool full)
{
    W::discard(m_body);
    m_body = new QWidget;
    m_body->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(m_body);
    v->setContentsMargins(16, 16, 16, 16);
    v->setSpacing(8);
    const QString status = t.value("status").toString();
    const QString tone = App::get().stageTone(status);
    const bool closed = !t.value("closed_at").toString().isEmpty();

    auto* head = W::row(12);
    head->addWidget(W::deviceTile(t.value("category").toString(), W::px(52), tone));
    auto* names = W::column(3);
    auto* model = W::text(t.value("model").toString().isEmpty() ? App::get().categoryName(t.value("category").toString())
                                                                : t.value("model").toString(), 18, 700);
    model->setWordWrap(true);
    names->addWidget(model);
    auto* sub = W::row(6);
    sub->addWidget(new Pill(closed ? QString("Closed") : App::get().stageName(status), closed ? QString("neutral") : tone, true));
    sub->addWidget(W::muted(t.value("number").toString(), 12));
    sub->addStretch();
    names->addLayout(sub);
    head->addLayout(names, 1);
    v->addLayout(head);
    if (!t.value("problem").toString().isEmpty()) {
        auto* p = W::muted(t.value("problem").toString(), 13);
        p->setWordWrap(true);
        v->addWidget(p);
    }
    v->addWidget(W::hline());

    auto* who = W::row(10);
    const QString client = t.value("client_name").toString();
    who->addWidget(W::avatar(client, 34));
    auto* wv = W::column(0);
    wv->addWidget(W::text(client, 13, 600));
    wv->addWidget(W::muted(Fmt::phone(t.value("client_phone").toString()), 12));
    who->addLayout(wv, 1);
    const int visits = t.value("client_visits").toInt();
    if (full && visits > 1)
        who->addWidget(new Pill(visits == 2 ? QString("1 past visit") : QString("%1 past visits").arg(visits - 1), "neutral"));
    v->addLayout(who);

    QLabel* val;
    v->addWidget(W::factRow("Serial", &val));
    val->setText(t.value("serial").toString().isEmpty() ? QString("—") : t.value("serial").toString());
    v->addWidget(W::factRow("Received", &val));
    val->setText(Fmt::when(t.value("received_at").toString()));
    v->addWidget(W::factRow(closed ? "Picked up" : "Ready by", &val));
    val->setText(closed ? Fmt::when(t.value("closed_at").toString()) : Fmt::due(t));
    if (App::get().isOverdue(t)) val->setStyleSheet(val->styleSheet() + QString("QLabel{color:%1;}").arg(Tones::fg("red").name()));
    v->addWidget(W::hline());
    v->addWidget(W::role("REPAIRS", "cap"));

    if (full) {
        const QJsonArray lines = t.value("lines").toArray();
        if (lines.isEmpty())
            v->addWidget(W::muted("No repairs listed yet", 12));
        int shown = 0;
        for (const QJsonValue& lv : lines) {
            if (++shown > 6) {
                v->addWidget(W::muted(QString("+ %1 more").arg(lines.size() - 6), 12));
                break;
            }
            const QJsonObject l = lv.toObject();
            auto* row = W::row(9);
            const bool done = l.value("done").toBool();
            auto* box = new QLabel;
            box->setFixedSize(18, 18);
            box->setAlignment(Qt::AlignCenter);
            if (done) {
                box->setPixmap(LineIcons::pixmap("check", Qt::white, 13));
                box->setStyleSheet(QString("background-color:%1;border-radius:9px;").arg(Tones::fg("green").name()));
            } else {
                box->setStyleSheet(QString("background:transparent;border-radius:9px;border:1.5px solid %1;").arg(W::mutedColor().name()));
            }
            row->addWidget(box);
            auto* name = W::text(l.value("description").toString(), 13, done ? 400 : 500, done ? W::mutedColor() : W::textColor());
            row->addWidget(name, 1);
            row->addWidget(W::text(Fmt::money(l.value("price").toDouble(), false), 13, 600));
            v->addLayout(row);
        }
    } else {
        v->addWidget(W::muted("Loading…", 12));
    }
    v->addStretch();
    v->addWidget(W::hline());
    const double total = t.value("total").toDouble();
    const double paid = t.value("paid").toDouble();
    v->addWidget(W::factRow("Total", &val));
    val->setText(Fmt::money(total));
    v->addWidget(W::factRow("Paid", &val));
    val->setText(Fmt::money(paid));
    auto* left = W::row(8);
    left->addWidget(W::text(total - paid < -0.0005 ? "Overpaid" : "Left to pay", 14, 700));
    left->addStretch();
    left->addWidget(W::text(Fmt::money(qAbs(total - paid)), 16, 800, Tones::fg(total - paid > 0.0005 ? "green" : "neutral")));
    v->addLayout(left);

    auto* acts = W::row(8);
    QPushButton* print = W::round("printer", QColor(), m_reportPrinting ? "Print the repair report" : "Print the ticket tag");
    QPushButton* edit = W::round("edit", QColor(), "Edit");
    QPushButton* open = W::button("Open ticket", "edit");
    acts->addWidget(print);
    acts->addWidget(edit);
    acts->addWidget(open, 1);
    v->addLayout(acts);
    print->setEnabled(full);
    edit->setEnabled(full);
    const QString id = t.value("id").toString();
    QObject::connect(open, &QPushButton::clicked, this, [id]() { Nav::openTicket(id); });
    QObject::connect(print, &QPushButton::clicked, this, [this, t]() {
        if (m_reportPrinting) Printing::repairReport(this, t);
        else Printing::ticketTag(this, t);
    });
    QObject::connect(edit, &QPushButton::clicked, this, [this, t]() {
        Dialogs::editTicket(this, t, [this](const QJsonObject& updated) { render(updated, true); });
    });
    m_layout->addWidget(m_body);
}
