#include "TicketPage.h"

#include "App.h"
#include "LineIcons.h"
#include "ModernDialog.h"
#include "Printing.h"
#include "SmallDialogs.h"
#include "Widgets.h"

#include <QBuffer>
#include <QFileInfo>
#include <QPainter>
#include <QPointer>
#include <QCompleter>
#include <QFileDialog>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QStandardPaths>
#include <QStringListModel>

namespace {
Api* api() { return App::get().api(); }

int stepFor(const QJsonObject& t)
{
    if (!t.value("closed_at").toString().isEmpty()) return 5;
    const QString kind = App::get().stageKind(t.value("status").toString());
    if (kind == "queue") return 0;
    if (kind == "active") return 1;
    if (kind == "waiting") return 2;
    return 3;   // ready or cancelled
}
} // namespace

TicketPage::TicketPage(QWidget* parent) : Page(parent)
{
    m_root = new QVBoxLayout(this);
    m_root->setContentsMargins(24, 18, 24, 18);
    m_root->setSpacing(14);
}

void TicketPage::open(const QString& id)
{
    if (id != m_id) {
        m_id = id;
        m_ticket = {};
        W::discard(m_body);
        m_body = W::muted("Loading…", 13);
        m_body->setParent(this);
        m_root->addWidget(m_body, 1, Qt::AlignCenter);
    }
    reload();
}

void TicketPage::reload()
{
    if (m_id.isEmpty()) return;
    const int request = ++m_request;
    api()->get("/api/v2/tickets/" + m_id, {}, this, [this, request](const Reply& r) {
        if (request != m_request) return;
        if (r.status == 404) {
            Toast::error(Nav::window(), "This ticket no longer exists.");
            Nav::back();
            return;
        }
        if (!r.ok()) {
            if (r.status != 0) Toast::error(Nav::window(), r.error());
            return;
        }
        render(r.json);
    });
}

void TicketPage::apply(const QJsonObject& updated)
{
    if (updated.value("id").toString() == m_id) render(updated);
}

void TicketPage::render(const QJsonObject& t)
{
    m_ticket = t;
    W::discard(m_body);
    m_body = new QWidget;
    m_body->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(m_body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(14);
    v->addWidget(buildHeader(t));

    QFrame* stepCard = W::card(10, 0);
    auto* stepper = new Stepper;
    const QString kind = App::get().stageKind(t.value("status").toString());
    stepper->set({"Received", "In progress", "Waiting", kind == "cancelled" ? "Unrepairable" : "Repaired",
                  "Picked up · archived"},
                 stepFor(t), kind == "cancelled" && t.value("closed_at").toString().isEmpty());
    W::cardLayout(stepCard)->addWidget(stepper);
    v->addWidget(stepCard);
    if (QWidget* call = buildContact(t)) v->addWidget(call);

    auto* cols = W::row(14);
    auto* leftContent = new QWidget;
    auto* left = new QVBoxLayout(leftContent);
    left->setContentsMargins(0, 0, 4, 0);
    left->setSpacing(14);
    left->addWidget(buildFacts(t));
    left->addWidget(buildRepairs(t), 1);
    cols->addWidget(W::scroll(leftContent), 3);
    cols->addWidget(buildHistory(t), 2);
    v->addLayout(cols, 1);
    m_root->addWidget(m_body, 1);
}

QWidget* TicketPage::buildContact(const QJsonObject& t)
{
    const QString kind = App::get().stageKind(t.value("status").toString());
    if (!t.value("closed_at").toString().isEmpty() || (kind != "ready" && kind != "cancelled")) return nullptr;
    const QString status = t.value("contact_status").toString();
    const QString contacted = t.value("contacted_at").toString();
    const QString pickup = t.value("pickup_at").toString();
    const QString again = t.value("call_again_at").toString();
    const bool due = !again.isEmpty() && Fmt::local(again) <= QDateTime::currentDateTime();
    const QString phone = t.value("client_phone").toString().isEmpty() ? QString() : "  ·  " + Fmt::phone(t.value("client_phone").toString());
    QString text, tone, button;
    if (contacted.isEmpty()) {
        text = "Client not called yet" + phone;
        tone = "amber";
        button = "Called the client";
    } else if (due) {
        text = status == "will_come" ? QString("Said they'd come %1 and hasn't yet: call again%2").arg(Fmt::when(pickup).toLower(), phone)
                                     : QString("No answer %1: call again%2").arg(Fmt::when(contacted).toLower(), phone);
        tone = "red";
        button = "Called again";
    } else if (status == "will_come") {
        text = pickup.isEmpty() ? QString("Called %1 · they'll come").arg(Fmt::when(contacted).toLower())
                                : QString("Called %1 · they'll come %2").arg(Fmt::when(contacted).toLower(), Fmt::when(pickup).toLower());
        tone = "blue";
        button = "Called again";
    } else {
        text = QString("Called %1: no answer · try again %2%3").arg(Fmt::when(contacted).toLower(), Fmt::when(again).toLower(), phone);
        tone = "amber";
        button = "Called again";
    }
    auto* strip = new QFrame;
    strip->setObjectName("callStrip");
    strip->setStyleSheet(QString("QFrame#callStrip{background-color:%1;border:none;border-radius:12px;}").arg(Tones::bg(tone).name()));
    auto* h = new QHBoxLayout(strip);
    h->setContentsMargins(14, 7, 8, 7);
    h->setSpacing(10);
    h->addWidget(W::icon("phonecall", Tones::fg(tone), 18));
    auto* label = W::text(text, 13, 600, Tones::fg(tone));
    label->setWordWrap(true);
    h->addWidget(label, 1);
    QPushButton* call = W::button(button, tone == "red" ? "delete" : "edit", "phonecall");
    connect(call, &QPushButton::clicked, this, [this]() {
        Dialogs::contactClient(this, m_ticket, [this](const QJsonObject& u) {
            apply(u);
            Toast::show(this, "Saved", u.value("contact_status").toString() == "no_answer" ? "You'll be reminded to call again."
                                                                                        : "You'll be reminded if they don't come.");
        });
    });
    h->addWidget(call);
    return strip;
}

QWidget* TicketPage::buildHeader(const QJsonObject& t)
{
    auto* w = new QWidget;
    w->setAttribute(Qt::WA_TranslucentBackground);
    auto* head = new QHBoxLayout(w);
    head->setContentsMargins(0, 0, 0, 0);
    head->setSpacing(12);
    QPushButton* back = W::round("chevl", QColor(), "Back");
    connect(back, &QPushButton::clicked, this, []() { Nav::back(); });
    head->addWidget(back);
    const QString status = t.value("status").toString();
    const bool closed = !t.value("closed_at").toString().isEmpty();
    head->addWidget(W::deviceTile(t.value("category").toString(), W::px(46), closed ? "neutral" : App::get().stageTone(status)));

    auto* names = W::column(0);
    auto* top = W::row(8);
    auto* title = W::role(t.value("model").toString().isEmpty() ? App::get().categoryName(t.value("category").toString())
                                                                : t.value("model").toString(), "pageTitle");
    top->addWidget(title);
    // The stage pill is a button: click it to move the ticket to another stage.
    auto* stageButton = new QPushButton;
    stageButton->setObjectName("statusButton");
    stageButton->setCursor(closed ? Qt::ArrowCursor : Qt::PointingHandCursor);
    stageButton->setToolTip(closed ? QString("Closed tickets keep their last stage") : QString("Change the stage"));
    auto* sbl = new QHBoxLayout(stageButton);
    sbl->setContentsMargins(0, 0, 0, 0);
    auto* pill = new Pill(closed ? QString("Closed · %1").arg(App::get().stageName(status)) : App::get().stageName(status) + "  ▾",
                          closed ? QString("neutral") : App::get().stageTone(status), true, 12);
    pill->setAttribute(Qt::WA_TransparentForMouseEvents);
    sbl->addWidget(pill);
    stageButton->setFixedSize(pill->sizeHint());
    top->addWidget(stageButton);
    top->addStretch();
    names->addLayout(top);
    names->addWidget(W::role(QString("%1 · received %2 by %3").arg(t.value("number").toString(), Fmt::when(t.value("received_at").toString()),
                                                                  t.value("received_by").toString()), "pageSub"));
    head->addLayout(names, 1);

    QPushButton* print = W::quiet("Print", "printer");
    print->setToolTip("Print the ticket tag or the repair report");
    QPushButton* edit = W::quiet("Edit", "edit");
    head->addWidget(print);
    head->addWidget(edit);
    QPushButton* action = nullptr;
    const QString kind = App::get().stageKind(status);
    if (closed) {
        action = W::quiet("Reopen", "undo");
        connect(action, &QPushButton::clicked, this, [this]() {
            if (!Dialogs::confirm(this, "Reopen ticket?", "The ticket goes back to the open list.", "Reopen", false)) return;
            api()->post("/api/v2/tickets/" + m_id + "/reopen", {}, this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                apply(r.json);
            });
        });
    } else if (kind == "ready" || kind == "cancelled") {
        action = W::button("Picked up", "add", "check");
        action->setToolTip("The client took the device: close the ticket and move it to the archive");
        connect(action, &QPushButton::clicked, this, [this]() {
            Dialogs::pickup(this, m_ticket, [this](const QJsonObject& u) {
                apply(u);
                Toast::show(this, u.value("number").toString() + " archived", "Picked up by " + u.value("client_name").toString());
            });
        });
    } else {
        // The two possible outcomes of a repair.
        QPushButton* failed = W::quiet("Unrepairable", "x");
        connect(failed, &QPushButton::clicked, this, [this]() { setStatus(stageOfKind("cancelled")); });
        head->addWidget(failed);
        action = W::button("Repaired", "add", "check");
        connect(action, &QPushButton::clicked, this, [this]() { setStatus(stageOfKind("ready")); });
    }
    head->addWidget(action);
    if (App::get().isAdmin()) {
        QPushButton* more = W::round("question", QColor(), "More");
        more->setIcon(LineIcons::icon("chevd", W::textColor(), 18));
        connect(more, &QPushButton::clicked, this, [this, more]() {
            QMenu menu(this);
            menu.addAction(LineIcons::icon("trash", Tones::fg("red"), 16), "Delete this ticket", [this]() {
                if (!Dialogs::confirm(this, "Delete ticket?", QString("%1 disappears from all lists. Its history is kept in the database.")
                                                                  .arg(m_ticket.value("number").toString())))
                    return;
                api()->del("/api/v2/tickets/" + m_id, this, [this](const Reply& r) {
                    if (!r.ok()) { Toast::error(this, r.error()); return; }
                    Toast::show(this, "Ticket deleted", QString(), "red", "trash");
                    Nav::back();
                });
            });
            menu.exec(more->mapToGlobal(QPoint(more->width() - menu.sizeHint().width(), more->height() + 4)));
        });
        head->addWidget(more);
    }

    connect(print, &QPushButton::clicked, this, [this, print]() {
        QMenu menu(this);
        menu.addAction(LineIcons::icon("note", W::textColor(), 16), "Repair report (stages, times and notes)",
                       [this]() { Printing::repairReport(this, m_ticket); });
        menu.addAction(LineIcons::icon("receipt", W::textColor(), 16), "Ticket tag (given when the device came in)",
                       [this]() { Printing::ticketTag(this, m_ticket); });
        menu.exec(print->mapToGlobal(QPoint(0, print->height() + 4)));
    });
    connect(edit, &QPushButton::clicked, this, [this]() {
        Dialogs::editTicket(this, m_ticket, [this](const QJsonObject& u) { apply(u); });
    });
    connect(stageButton, &QPushButton::clicked, this, [this, stageButton, closed]() {
        if (closed) return;
        QMenu menu(this);
        for (const QJsonValue& v : App::get().stages()) {
            const QJsonObject s = v.toObject();
            QPixmap dot(12, 12);
            dot.fill(Qt::transparent);
            QPainter p(&dot);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(Tones::fg(s.value("tone").toString()));
            p.drawEllipse(1, 1, 10, 10);
            p.end();
            QAction* a = menu.addAction(QIcon(dot), s.value("name").toString(), [this, key = s.value("key").toString()]() { setStatus(key); });
            a->setEnabled(s.value("key").toString() != m_ticket.value("status").toString());
        }
        menu.exec(stageButton->mapToGlobal(QPoint(0, stageButton->height() + 4)));
    });
    return w;
}

QString TicketPage::stageOfKind(const QString& kind) const
{
    for (const QJsonValue& v : App::get().stages())
        if (v.toObject().value("kind").toString() == kind) return v.toObject().value("key").toString();
    return QString();
}

void TicketPage::setStatus(const QString& key)
{
    if (key.isEmpty()) {
        Toast::error(this, "That stage doesn't exist. Add it in Settings → Workflow.");
        return;
    }
    Dialogs::moveStage(this, m_ticket, key, [this](const QJsonObject& u) {
        apply(u);
        Toast::show(this, QString("%1 → %2").arg(u.value("number").toString(), App::get().stageName(u.value("status").toString())),
                    "Saved in the repair history");
    });
}

QWidget* TicketPage::buildFacts(const QJsonObject& t)
{
    QFrame* facts = W::card(14, 6);
    auto* fh = W::row(24);
    auto* c1 = W::column(4);

    auto* who = new Clickable;
    if (t.value("client_id").toString().isEmpty()) who->setCursor(Qt::ArrowCursor);
    who->setToolTip("Open the client");
    auto* wl = new QHBoxLayout(who);
    wl->setContentsMargins(4, 4, 4, 4);
    wl->setSpacing(10);
    const QString name = t.value("client_name").toString();
    wl->addWidget(W::avatar(name, 38));
    auto* wv = W::column(0);
    wv->addWidget(W::text(name, 14, 700));
    const int visits = t.value("client_visits").toInt();
    QString sub = Fmt::phone(t.value("client_phone").toString());
    if (visits > 1) sub += (sub.isEmpty() ? "" : " · ") + QString("%1 past visit%2").arg(visits - 1).arg(visits == 2 ? "" : "s");
    wv->addWidget(W::muted(sub.isEmpty() ? QString("No phone") : sub, 12));
    wl->addLayout(wv, 1);
    connect(who, &Clickable::clicked, this, [id = t.value("client_id").toString()]() { if (!id.isEmpty()) Nav::openClient(id); });
    c1->addWidget(who);
    c1->addSpacing(4);
    c1->addWidget(W::text("Client says", 11, 700, W::mutedColor()));
    auto* said = W::text(t.value("problem").toString().isEmpty() ? QString("—") : t.value("problem").toString(), 13);
    said->setWordWrap(true);
    said->setTextInteractionFlags(Qt::TextSelectableByMouse);
    c1->addWidget(said);
    if (!t.value("notes").toString().isEmpty()) {
        c1->addSpacing(2);
        c1->addWidget(W::text("Notes", 11, 700, W::mutedColor()));
        auto* n = W::text(t.value("notes").toString(), 12);
        n->setWordWrap(true);
        c1->addWidget(n);
    }
    c1->addStretch();
    fh->addLayout(c1, 1);

    auto* c2 = W::column(2);
    QLabel* val;
    c2->addWidget(W::factRow("Device type", &val));
    val->setText(App::get().categoryName(t.value("category").toString()));
    c2->addWidget(W::factRow("Serial / IMEI", &val));
    val->setText(t.value("serial").toString().isEmpty() ? QString("—") : t.value("serial").toString());

    // Unlock code: hidden until someone asks for it.
    auto* unlockRow = new QWidget;
    unlockRow->setAttribute(Qt::WA_TranslucentBackground);
    auto* ul = new QHBoxLayout(unlockRow);
    ul->setContentsMargins(0, 1, 0, 1);
    ul->addWidget(W::muted("Unlock code", 12));
    ul->addStretch();
    const QString code = t.value("unlock_code").toString();
    auto* codeLabel = W::text(code.isEmpty() ? QString("—") : QString("••••••"), 13, 600);
    codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    ul->addWidget(codeLabel);
    if (!code.isEmpty()) {
        auto* eye = new QPushButton;
        eye->setCheckable(true);
        eye->setCursor(Qt::PointingHandCursor);
        eye->setToolTip("Show the unlock code");
        eye->setIcon(LineIcons::icon("eye", W::mutedColor(), 15));
        eye->setStyleSheet("QPushButton{background:transparent;border:none;padding:0;min-height:0;min-width:0;}");
        connect(eye, &QPushButton::toggled, codeLabel, [codeLabel, code](bool on) { codeLabel->setText(on ? code : QString("••••••")); });
        ul->addWidget(eye);
    }
    c2->addWidget(unlockRow);

    QStringList acc;
    for (const QJsonValue& a : t.value("accessories").toArray()) acc << a.toString();
    c2->addWidget(W::factRow("Left with device", &val));
    val->setText(acc.isEmpty() ? QString("Nothing") : acc.join(", "));
    val->setWordWrap(true);
    val->setMaximumWidth(W::px(240));
    val->setAlignment(Qt::AlignRight);
    c2->addWidget(W::factRow("Condition", &val));
    val->setText(t.value("condition").toString().isEmpty() ? QString("—") : t.value("condition").toString());
    val->setWordWrap(true);
    val->setMaximumWidth(W::px(240));
    val->setAlignment(Qt::AlignRight);
    c2->addWidget(W::factRow("Ready by", &val));
    val->setText(Fmt::due(t));
    if (App::get().isOverdue(t)) val->setStyleSheet(val->styleSheet() + QString("QLabel{color:%1;}").arg(Tones::fg("red").name()));
    const int warranty = t.value("warranty_days").toInt();
    c2->addWidget(W::factRow("Warranty", &val));
    const QDateTime closed = Fmt::local(t.value("closed_at").toString());
    if (warranty <= 0) val->setText("None");
    else if (closed.isValid())
        val->setText(closed.addDays(warranty) > QDateTime::currentDateTime() ? "Until " + closed.addDays(warranty).toString("dd/MM/yyyy")
                                                                            : QString("Ended %1").arg(closed.addDays(warranty).toString("dd/MM/yyyy")));
    else val->setText(QString("%1 days after pickup").arg(warranty));
    fh->addLayout(c2, 1);
    W::cardLayout(facts)->addLayout(fh);
    return facts;
}

QWidget* TicketPage::buildRepairs(const QJsonObject& t)
{
    QFrame* rep = W::card(14, 6);
    QVBoxLayout* rv = W::cardLayout(rep);
    const QJsonArray lines = t.value("lines").toArray();
    int done = 0;
    for (const QJsonValue& v : lines) if (v.toObject().value("done").toBool()) ++done;
    auto* rh = W::row(8);
    rh->addWidget(W::text("Repairs and parts", 14, 700), 1);
    if (!lines.isEmpty())
        rh->addWidget(new Pill(QString("%1 of %2 done").arg(done).arg(lines.size()), done == lines.size() ? "green" : "blue", false, 11));
    rv->addLayout(rh);

    for (const QJsonValue& v : lines) {
        const QJsonObject l = v.toObject();
        const bool isDone = l.value("done").toBool();
        auto* row = W::row(9);
        auto* box = new QPushButton;
        box->setCursor(Qt::PointingHandCursor);
        box->setToolTip(isDone ? "Mark as not done" : "Mark as done");
        box->setFixedSize(20, 20);
        if (isDone) {
            box->setIcon(LineIcons::icon("check", Qt::white, 13));
            box->setStyleSheet(QString("QPushButton{background-color:%1;border:none;border-radius:10px;padding:0;min-height:0;min-width:0;}").arg(Tones::fg("green").name()));
        } else {
            box->setStyleSheet(QString("QPushButton{background:transparent;border:1.5px solid %1;border-radius:10px;padding:0;min-height:0;min-width:0;}"
                                       "QPushButton:hover{border-color:%2;}").arg(W::mutedColor().name(), Tones::fg("green").name()));
        }
        connect(box, &QPushButton::clicked, this, [this, l, isDone]() {
            api()->put("/api/v2/lines/" + l.value("id").toString(), QJsonObject{{"done", !isDone}}, this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                apply(r.json);
            });
        });
        row->addWidget(box);
        row->addWidget(W::text(l.value("description").toString(), 13, isDone ? 400 : 500, isDone ? W::mutedColor() : W::textColor()), 1);
        if (isDone && !l.value("done_by").toString().isEmpty()) row->addWidget(W::muted(l.value("done_by").toString(), 12));
        auto* price = new QPushButton(Fmt::money(l.value("price").toDouble(), false));
        price->setCursor(Qt::PointingHandCursor);
        price->setToolTip("Change the name or price");
        price->setStyleSheet(QString("QPushButton{background:transparent;border:none;padding:0 2px;min-height:0;font-weight:600;color:%1;}"
                                     "QPushButton:hover{color:%2;}").arg(W::textColor().name(), W::accentColor().name()));
        connect(price, &QPushButton::clicked, this, [this, l]() { Dialogs::editLinePrice(this, l, [this](const QJsonObject& u) { apply(u); }); });
        row->addWidget(price);
        auto* remove = new QPushButton;
        remove->setCursor(Qt::PointingHandCursor);
        remove->setToolTip("Remove");
        remove->setIcon(LineIcons::icon("x", W::mutedColor(), 13));
        remove->setStyleSheet("QPushButton{background:transparent;border:none;padding:2px;min-height:0;min-width:0;}");
        connect(remove, &QPushButton::clicked, this, [this, l]() {
            if (!Dialogs::confirm(this, "Remove repair?", QString("Remove \"%1\" from this ticket?").arg(l.value("description").toString()), "Remove"))
                return;
            api()->del("/api/v2/lines/" + l.value("id").toString(), this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                apply(r.json);
            });
        });
        row->addWidget(remove);
        rv->addLayout(row);
    }

    // Add a repair: templates suggest the usual price.
    auto* addRow = W::row(8);
    auto* input = new QLineEdit;
    input->setPlaceholderText("Add a repair or part… templates fill in the price");
    input->addAction(LineIcons::icon("plus", W::mutedColor(), 16), QLineEdit::LeadingPosition);
    QStringList names;
    for (const QJsonValue& v : App::get().templates()) names << v.toObject().value("name").toString();
    auto* completer = new QCompleter(new QStringListModel(names, input), input);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    input->setCompleter(completer);
    QLineEdit* price = ModernDialog::moneyEdit(rep);
    price->setPlaceholderText("price");
    price->setFixedWidth(W::px(140));
    QPushButton* add = W::button("Add", "edit");
    addRow->addWidget(input, 1);
    addRow->addWidget(price);
    addRow->addWidget(add);
    rv->addLayout(addRow);
    auto fillPrice = [input, price]() {
        for (const QJsonValue& v : App::get().templates())
            if (v.toObject().value("name").toString().compare(input->text().trimmed(), Qt::CaseInsensitive) == 0
                && v.toObject().value("price").toDouble() > 0 && price->text().isEmpty())
                price->setText(Fmt::money(v.toObject().value("price").toDouble(), false));
    };
    connect(completer, qOverload<const QString&>(&QCompleter::activated), input, [fillPrice, price](const QString&) {
        fillPrice();
        price->setFocus();
    });
    auto submit = [this, input, price, fillPrice]() {
        if (input->text().trimmed().isEmpty()) return;
        fillPrice();
        api()->post("/api/v2/tickets/" + m_id + "/lines",
                    QJsonObject{{"description", input->text().trimmed()}, {"price", ModernDialog::moneyValue(price)}}, this,
                    [this](const Reply& r) {
                        if (!r.ok()) { Toast::error(this, r.error()); return; }
                        apply(r.json);
                    });
    };
    connect(add, &QPushButton::clicked, this, submit);
    connect(input, &QLineEdit::returnPressed, this, [price, input, fillPrice]() {
        fillPrice();
        if (price->text().isEmpty()) price->setFocus();
        else emit price->returnPressed();
        Q_UNUSED(input);
    });
    connect(price, &QLineEdit::returnPressed, this, submit);

    // Photos at intake.
    rv->addSpacing(8);
    rv->addWidget(W::role("PHOTOS", "cap"));
    auto* photos = new FlowLayout(nullptr, 8);
    auto* photoBox = new QWidget;
    photoBox->setAttribute(Qt::WA_TranslucentBackground);
    photoBox->setLayout(photos);
    for (const QJsonValue& v : t.value("photos").toArray()) {
        const QJsonObject ph = v.toObject();
        auto* b = new QPushButton;
        b->setObjectName("photoThumb");
        b->setCursor(Qt::PointingHandCursor);
        b->setFixedSize(W::px(108), W::px(76));
        b->setToolTip(ph.value("caption").toString());
        b->setIcon(LineIcons::icon("image", W::mutedColor(), 22));
        b->setIconSize(QSize(22, 22));
        QPointer<QPushButton> guard(b);
        api()->get("/api/v2/photos/" + ph.value("id").toString(), {}, b, [guard](const Reply& r) {
            QImage img;
            if (!guard || !r.ok() || !img.loadFromData(r.raw)) return;
            const QSize s = guard->size() - QSize(6, 6);
            guard->setIcon(QIcon(QPixmap::fromImage(img.scaled(s * 2, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation))));
            guard->setIconSize(s);
        });
        connect(b, &QPushButton::clicked, this, [this, ph]() {
            Dialogs::showPhoto(this, ph, m_ticket, [this](const QJsonObject& u) { apply(u); });
        });
        photos->addWidget(b);
    }
    QPushButton* addPhoto = W::round("plus", QColor(), "Add photos (front, back, damage…)");
    connect(addPhoto, &QPushButton::clicked, this, &TicketPage::addPhoto);
    photos->addWidget(addPhoto);
    rv->addWidget(photoBox);
    rv->addStretch();

    rv->addWidget(W::hline());
    auto* totals = W::row(26);
    const double total = t.value("total").toDouble();
    const double paid = t.value("paid").toDouble();
    auto stat = [&](const QString& label, const QString& val, const QColor& c = QColor()) {
        auto* s = W::column(0);
        s->addWidget(W::muted(label, 11));
        s->addWidget(W::text(val, 16, 800, c));
        return s;
    };
    totals->addLayout(stat("Total", Fmt::money(total)));
    auto* paidButton = new Clickable;
    paidButton->setToolTip("See or remove payments");
    auto* pl = new QHBoxLayout(paidButton);
    pl->setContentsMargins(4, 2, 4, 2);
    pl->addLayout(stat(QString("Paid (%1)").arg(t.value("payments").toArray().size()), Fmt::money(paid)));
    connect(paidButton, &Clickable::clicked, this, [this]() { Dialogs::payments(this, m_ticket, [this](const QJsonObject& u) { apply(u); }); });
    totals->addWidget(paidButton);
    totals->addLayout(stat(total - paid < -0.0005 ? "Overpaid" : "Left to pay", Fmt::money(qAbs(total - paid)),
                           Tones::fg(total - paid > 0.0005 ? "green" : "neutral")));
    totals->addStretch();
    QPushButton* pay = W::quiet("Add payment", "cash");
    connect(pay, &QPushButton::clicked, this, [this]() { Dialogs::addPayment(this, m_ticket, [this](const QJsonObject& u) { apply(u); }); });
    totals->addWidget(pay);
    rv->addLayout(totals);
    return rep;
}

QWidget* TicketPage::buildHistory(const QJsonObject& t)
{
    QFrame* tl = W::card(14, 6);
    QVBoxLayout* tv = W::cardLayout(tl);
    tv->addWidget(W::text("History", 14, 700));
    auto* listContent = new QWidget;
    auto* list = new QVBoxLayout(listContent);
    list->setContentsMargins(0, 4, 6, 0);
    list->setSpacing(10);
    for (const QJsonValue& v : t.value("history").toArray()) {
        const QJsonObject h = v.toObject();
        const QString action = h.value("action").toString();
        QString icon = "edit", tone = "neutral";
        if (action == "received") { icon = "plus"; }
        else if (action == "status") { icon = "move"; tone = "blue"; }
        else if (action == "repair") { icon = "wrench"; tone = h.value("details").toString().startsWith("Finished") ? "green" : "blue"; }
        else if (action == "payment") { icon = "cash"; tone = "green"; }
        else if (action == "pickup") { icon = "check"; tone = "green"; }
        else if (action == "note") { icon = "note"; tone = "amber"; }
        else if (action == "photo") { icon = "image"; }
        else if (action == "delete") { icon = "trash"; tone = "red"; }
        auto* r = W::row(10);
        auto* d = new QLabel;
        d->setFixedSize(28, 28);
        d->setAlignment(Qt::AlignCenter);
        d->setPixmap(LineIcons::pixmap(icon, Tones::fg(tone), 15));
        d->setStyleSheet(QString("background-color:%1;border-radius:14px;").arg(Tones::bg(tone).name()));
        r->addWidget(d, 0, Qt::AlignTop);
        auto* n = W::column(0);
        auto* what = W::text(h.value("details").toString(), 13, action == "note" ? 400 : 500);
        what->setWordWrap(true);
        what->setTextInteractionFlags(Qt::TextSelectableByMouse);
        n->addWidget(what);
        if (!h.value("note").toString().isEmpty()) {
            auto* note = W::text(h.value("note").toString(), 12, 400);
            note->setWordWrap(true);
            note->setTextInteractionFlags(Qt::TextSelectableByMouse);
            note->setStyleSheet(note->styleSheet() + QString("QLabel{background-color:%1;border-radius:8px;padding:6px 8px;}")
                                                         .arg(Tones::bg("amber").name()));
            n->addWidget(note);
        }
        n->addWidget(W::muted(h.value("actor").toString() + " · " + Fmt::when(h.value("at").toString()), 11));
        r->addLayout(n, 1);
        list->addLayout(r);
    }
    list->addStretch();
    tv->addWidget(W::scroll(listContent), 1);
    auto* note = new QLineEdit;
    note->setPlaceholderText("Write a note and press Enter…");
    note->addAction(LineIcons::icon("note", W::mutedColor(), 16), QLineEdit::LeadingPosition);
    connect(note, &QLineEdit::returnPressed, this, [this, note]() {
        const QString text = note->text().trimmed();
        if (text.isEmpty()) return;
        note->setEnabled(false);
        api()->post("/api/v2/tickets/" + m_id + "/notes", QJsonObject{{"text", text}}, this, [this, note](const Reply& r) {
            if (!r.ok()) { note->setEnabled(true); Toast::error(this, r.error()); return; }
            apply(r.json);
        });
    });
    tv->addWidget(note);
    return tl;
}

void TicketPage::addPhoto()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, "Add photos", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        "Images (*.jpg *.jpeg *.png *.webp *.bmp *.heic)");
    for (const QString& file : files) {
        QImageReader reader(file);
        reader.setAutoTransform(true);   // phone photos keep their rotation
        QImage img = reader.read();
        if (img.isNull()) {
            Toast::error(this, "This file isn't a picture Fixly can read: " + QFileInfo(file).fileName());
            continue;
        }
        if (qMax(img.width(), img.height()) > 1600)
            img = img.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        img.convertToFormat(QImage::Format_RGB32).save(&buffer, "JPEG", 82);
        api()->post("/api/v2/tickets/" + m_id + "/photos",
                    QJsonObject{{"caption", QFileInfo(file).completeBaseName()}, {"mime", "image/jpeg"},
                                {"data", QString::fromLatin1(bytes.toBase64())}}, this,
                    [this](const Reply& r) {
                        if (!r.ok()) { Toast::error(this, r.error()); return; }
                        apply(r.json);
                    });
    }
}
