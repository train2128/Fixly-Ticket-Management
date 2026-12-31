#include "NewTicketDialog.h"

#include "Animations.h"
#include "App.h"
#include "LineIcons.h"
#include "MessageDialog.h"
#include "Printing.h"
#include "Widgets.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QCompleter>
#include <QDateEdit>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QStandardItemModel>
#include <QStringListModel>
#include "TableDelegates.h"
#include <QStyle>
#include <QTimeEdit>
#include <QTimer>

namespace {
const QStringList kAccessories{"Charger", "Cable", "Case", "SIM", "Memory card", "Battery", "Remote", "Box"};
}

NewTicketDialog::NewTicketDialog(const QJsonObject& prefill, QWidget* parent)
    : ModernDialog(Look::Card, "wrench", Tone::Accent, "Receive a device",
                   "Takes under a minute. Everything else can wait.", W::px(580), parent)
{
    // The form scrolls on small screens so the window always fits.
    auto* content = new QWidget;
    m_form = new QVBoxLayout(content);
    m_form->setContentsMargins(0, 0, 6, 0);
    m_form->setSpacing(10);
    QScrollArea* scroll = W::scroll(content);
    const int screenH = (parent && parent->screen() ? parent->screen() : QGuiApplication::primaryScreen())->availableGeometry().height();
    scroll->setMinimumWidth(W::px(580) - 44);
    scroll->setFixedHeight(qMax(300, qMin(W::px(640), screenH - 290)));
    body()->addWidget(scroll);

    m_phone = new QLineEdit;
    m_phone->setPlaceholderText(App::get().flag("require_phone") ? "Phone number (required)" : "Phone number");
    m_name = new QLineEdit;
    m_name->setPlaceholderText("Client name");
    m_form->addWidget(pair("Client phone", m_phone, "Client name", m_name));

    m_types = new Chips(false);
    auto* typeBox = new QWidget;
    typeBox->setAttribute(Qt::WA_TranslucentBackground);
    auto* typeLayout = new QVBoxLayout(typeBox);
    typeLayout->setContentsMargins(0, 0, 0, 0);
    typeLayout->addWidget(m_types);
    m_form->addWidget(field("Device", typeBox));
    buildTypes();

    m_model = new QLineEdit;
    m_model->setPlaceholderText("Brand and model, e.g. JBL Charge 5");
    m_serial = new QLineEdit;
    m_serial->setPlaceholderText("Serial or IMEI (optional)");
    m_form->addWidget(pair("Model", m_model, "Serial / IMEI", m_serial));
    m_problem = new QLineEdit;
    m_problem->setPlaceholderText("What does the client say is wrong?");
    m_form->addWidget(field("Problem", m_problem));

    auto* accBox = new QWidget;
    accBox->setAttribute(Qt::WA_TranslucentBackground);
    auto* accLayout = new QVBoxLayout(accBox);
    accLayout->setContentsMargins(0, 0, 0, 0);
    accLayout->setSpacing(6);
    m_accessories = new Chips(true);
    for (const QString& a : kAccessories) m_accessories->add(a, a);
    accLayout->addWidget(m_accessories);
    m_otherItems = new QLineEdit;
    m_otherItems->setPlaceholderText("Anything else left with it (optional)");
    accLayout->addWidget(m_otherItems);
    m_form->addWidget(field("Left with the device", accBox));
    m_condition = new QLineEdit;
    m_condition->setPlaceholderText("Scratches, cracks, missing screws…");
    m_unlock = new QLineEdit;
    m_unlock->setPlaceholderText("PIN, pattern or password");
    m_form->addWidget(pair("Condition", m_condition, "Unlock code", m_unlock));

    auto* group = new QFrame;
    group->setObjectName("modalGroup");
    m_lines = new QVBoxLayout(group);
    m_lines->setContentsMargins(12, 8, 12, 8);
    m_lines->setSpacing(4);
    m_lineInput = new QLineEdit;
    m_lineInput->setObjectName("ghostEdit");
    m_lineInput->setPlaceholderText("Add a repair and press Enter (templates fill in the price)");
    m_lineInput->addAction(LineIcons::icon("plus", W::mutedColor(), 16), QLineEdit::LeadingPosition);
    QStringList names;
    for (const QJsonValue& v : App::get().templates()) names << v.toObject().value("name").toString();
    auto* completer = new QCompleter(new QStringListModel(names, this), this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    m_lineInput->setCompleter(completer);
    m_lines->addWidget(m_lineInput);
    m_form->addWidget(field("Planned repairs", group));

    m_advance = ModernDialog::moneyEdit(this);
    // Ready-by is optional: most repairs are simply "when it's fixed".
    m_dueChoice = new QComboBox;
    m_dueChoice->addItem("When it's fixed (no date)", -1);
    m_dueChoice->addItem("Today", 0);
    m_dueChoice->addItem("Tomorrow", 1);
    m_dueChoice->addItem("In 2 days", 2);
    m_dueChoice->addItem("In 3 days", 3);
    m_dueChoice->addItem("In a week", 7);
    m_dueChoice->addItem("Pick a date…", 99);
    m_form->addWidget(pair("Advance paid", m_advance, "Ready by", m_dueChoice));
    m_dueDate = new QDateEdit(QDate::currentDate().addDays(2));
    m_dueDate->setCalendarPopup(true);
    m_dueDate->setDisplayFormat("ddd dd/MM/yyyy");
    m_dueDate->setMinimumDate(QDate::currentDate().addDays(-1));
    m_dueTime = new QTimeEdit(QTime(18, 0));
    m_dueTime->setDisplayFormat("HH:mm");
    m_dueRow = pair("Date", m_dueDate, "Time", m_dueTime);
    m_dueRow->hide();
    m_form->addWidget(m_dueRow);
    connect(m_dueChoice, &QComboBox::activated, this, [this]() {
        const int days = m_dueChoice->currentData().toInt();
        m_dueRow->setVisible(days >= 0);
        if (days >= 0 && days != 99) {
            m_dueDate->setDate(QDate::currentDate().addDays(days));
            m_dueTime->setTime(days == 0 ? QTime(qMin(QTime::currentTime().hour() + 3, 20), 0) : QTime(18, 0));
        }
    });

    QLabel* stripLabel;
    QFrame* strip = resultStrip(&stripLabel, &m_total);
    stripLabel->setText("Estimated total");
    m_form->addWidget(strip);
    m_error = new QLabel;
    m_error->setObjectName("modalMatch");
    m_error->setProperty("bad", true);
    m_error->setWordWrap(true);
    m_error->hide();
    m_form->addWidget(m_error);
    m_form->addStretch();

    m_side = addSidePanel("Client and device", W::px(300));
    showClient({});

    m_main = addFooter(App::get().flag("print_on_receive") ? "Create ticket and print tag" : "Create ticket",
                       App::get().flag("print_on_receive") ? "printer" : "check", "add");
    connect(m_main, &QPushButton::clicked, this, &NewTicketDialog::submit);

    m_lookupTimer = new QTimer(this);
    m_lookupTimer->setSingleShot(true);
    m_lookupTimer->setInterval(350);
    connect(m_lookupTimer, &QTimer::timeout, this, &NewTicketDialog::lookupPhone);
    connect(m_phone, &QLineEdit::textEdited, this, [this]() {
        m_clientId.clear();
        m_lookupTimer->start();
    });
    connect(m_name, &QLineEdit::textEdited, this, [this]() {
        // Typing a different name means a different person on the same phone.
        if (!m_clientId.isEmpty()) m_clientId.clear();
    });
    attachSuggestions(m_phone, true);
    attachSuggestions(m_name, false);
    connect(m_model, &QLineEdit::textEdited, this, [this]() { m_deviceId.clear(); });
    connect(m_serial, &QLineEdit::textEdited, this, [this]() { m_deviceId.clear(); });
    connect(m_lineInput, &QLineEdit::returnPressed, this, [this]() {
        const QString text = m_lineInput->text().trimmed();
        if (text.isEmpty()) return;
        double price = 0;
        for (const QJsonValue& v : App::get().templates())
            if (v.toObject().value("name").toString().compare(text, Qt::CaseInsensitive) == 0)
                price = v.toObject().value("price").toDouble();
        addLine(text, price);
        m_lineInput->clear();
    });
    connect(completer, qOverload<const QString&>(&QCompleter::activated), this, [this](const QString&) {
        QTimer::singleShot(0, m_lineInput, [this]() { emit m_lineInput->returnPressed(); });
    });

    // Prefill from "Receive this device again" or a client's profile.
    const QJsonObject c = prefill.value("client").toObject();
    if (!c.isEmpty()) {
        m_phone->setText(c.value("phone").toString());
        m_name->setText(c.value("name").toString());
        m_clientId = c.value("id").toString();
        lookupPhone();
    }
    const QJsonObject d = prefill.value("device").toObject();
    if (!d.isEmpty()) pickDevice(d);
    else chooseType("phone");
    updateTotal();
    QTimer::singleShot(0, this, [this, c]() { (c.isEmpty() ? m_phone : m_problem)->setFocus(); });
}

QWidget* NewTicketDialog::field(const QString& label, QWidget* w)
{
    auto* box = new QWidget;
    box->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(5);
    auto* cap = new QLabel(label);
    cap->setObjectName("modalFieldLabel");
    v->addWidget(cap);
    v->addWidget(w);
    return box;
}

QWidget* NewTicketDialog::pair(const QString& l1, QWidget* w1, const QString& l2, QWidget* w2)
{
    auto* box = new QWidget;
    box->setAttribute(Qt::WA_TranslucentBackground);
    auto* h = new QHBoxLayout(box);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    h->addWidget(field(l1, w1), 1);
    h->addWidget(field(l2, w2), 1);
    return box;
}

void NewTicketDialog::buildTypes()
{
    m_types->clear();
    QStringList shown;
    for (const QJsonValue& v : App::get().categories()) {
        const QJsonObject c = v.toObject();
        if (!c.value("pinned").toBool() && c.value("key").toString() != m_type) continue;
        shown << c.value("key").toString();
        QPushButton* b = m_types->add(c.value("key").toString(), c.value("name").toString(),
                                      LineIcons::pixmap(c.value("icon").toString(), W::textColor(), 16));
        connect(b, &QPushButton::clicked, this, [this, key = c.value("key").toString()]() { chooseType(key); });
    }
    // "More types…" lists everything, including the ones added in Settings.
    QPushButton* more = m_types->add("__more", "More types…", LineIcons::pixmap("chevd", W::textColor(), 14));
    more->setCheckable(false);
    disconnect(more, nullptr, m_types, nullptr);
    connect(more, &QPushButton::clicked, this, [this, more]() {
        QMenu menu(this);
        for (const QJsonValue& v : App::get().categories()) {
            const QJsonObject c = v.toObject();
            menu.addAction(LineIcons::icon(c.value("icon").toString(), W::textColor(), 16), c.value("name").toString(),
                           [this, key = c.value("key").toString()]() { chooseType(key); });
        }
        menu.exec(more->mapToGlobal(QPoint(0, more->height() + 4)));
    });
    m_types->setCurrent(m_type);
}

void NewTicketDialog::chooseType(const QString& key)
{
    const bool known = !App::get().category(key).isEmpty();
    m_type = known ? key : QString("other");
    buildTypes();
    // Icons on the chosen chip turn white like POSBox's checked chips.
    for (QPushButton* b : m_types->findChildren<QPushButton*>("discountChip")) {
        const QString value = b->property("chipValue").toString();
        if (value == "__more") continue;
        b->setIcon(LineIcons::icon(App::get().categoryIcon(value), value == m_type ? QColor(Qt::white) : W::textColor(), 16));
    }
}

// Typing in the phone or name field lists clients who already exist.
void NewTicketDialog::attachSuggestions(QLineEdit* field, bool byPhone)
{
    auto* model = new QStandardItemModel(this);
    auto* completer = new QCompleter(model, this);
    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    completer->setCompletionRole(Qt::UserRole + 1);
    completer->setMaxVisibleItems(8);
    completer->popup()->setMinimumWidth(W::px(340));
    field->setCompleter(completer);
    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(220);
    connect(field, &QLineEdit::textEdited, timer, qOverload<>(&QTimer::start));
    connect(timer, &QTimer::timeout, this, [this, field, model, completer, byPhone]() {
        const QString text = field->text().trimmed();
        if (text.size() < 2 || !m_clientId.isEmpty()) { model->clear(); return; }
        QUrlQuery q;
        q.addQueryItem("q", text);
        const int request = ++m_suggest;
        App::get().api()->get("/api/v2/clients", q, this, [this, field, model, completer, byPhone, request](const Reply& r) {
            if (request != m_suggest || !r.ok() || !field->hasFocus()) return;
            model->clear();
            int n = 0;
            for (const QJsonValue& v : r.json.value("items").toArray()) {
                if (++n > 8) break;
                const QJsonObject c = v.toObject();
                const QString phone = Fmt::phone(c.value("phone").toString());
                auto* item = new QStandardItem(avatarPixmap(c.value("name").toString(), 22),
                                               c.value("name").toString() + (phone.isEmpty() ? QString() : "   ·   " + phone));
                item->setData(byPhone ? c.value("phone").toString() : c.value("name").toString(), Qt::UserRole + 1);
                item->setData(c, Qt::UserRole + 2);
                model->appendRow(item);
            }
            if (model->rowCount() > 0) completer->complete();
        });
    });
    connect(completer, qOverload<const QModelIndex&>(&QCompleter::activated), this, [this](const QModelIndex& index) {
        useClient(index.data(Qt::UserRole + 2).toJsonObject());
    });
}

void NewTicketDialog::useClient(const QJsonObject& c)
{
    if (c.isEmpty()) return;
    m_clientId = c.value("id").toString();
    m_name->setText(c.value("name").toString());
    m_phone->setText(c.value("phone").toString());
    lookupPhone();
    m_model->setFocus();
}

void NewTicketDialog::lookupPhone()
{
    QString digits;
    for (const QChar c : m_phone->text()) if (c.isDigit()) digits += c;
    if (digits.size() < 6 && !m_clientId.isEmpty()) {
        // A client without a usable phone: show them from their profile instead.
        const int request = ++m_lookup;
        App::get().api()->get("/api/v2/clients/" + m_clientId, {}, this, [this, request](const Reply& r) {
            if (request != m_lookup || !r.ok()) return;
            showClient(r.json);
        });
        return;
    }
    if (digits.size() < 6) {
        m_phone->setProperty("state", QVariant());
        m_phone->style()->unpolish(m_phone);
        m_phone->style()->polish(m_phone);
        if (m_clientId.isEmpty()) showClient({});
        return;
    }
    const int request = ++m_lookup;
    QUrlQuery q;
    q.addQueryItem("phone", m_phone->text());
    App::get().api()->get("/api/v2/clients/lookup", q, this, [this, request](const Reply& r) {
        if (request != m_lookup || !r.ok()) return;
        showClient(r.json);
    });
}

void NewTicketDialog::showClient(const QJsonObject& answer)
{
    W::discard(m_sideBody);
    m_sideBody = new QWidget;
    m_sideBody->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(m_sideBody);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);
    const QJsonObject c = answer.value("client").toObject();
    if (c.isEmpty()) {
        m_phone->setProperty("state", QVariant());
        v->addSpacing(40);
        auto* e = W::muted("Type a phone number.\nIf this client has been here\nbefore, their devices and\nhistory appear here.", 13);
        e->setAlignment(Qt::AlignCenter);
        v->addWidget(e);
        v->addStretch();
    } else {
        m_clientId = c.value("id").toString();
        if (m_name->text().trimmed().isEmpty() || m_name->text() != c.value("name").toString())
            m_name->setText(c.value("name").toString());
        m_phone->setProperty("state", "valid");
        auto* h = W::row(10);
        h->addWidget(W::avatar(c.value("name").toString(), 40));
        auto* n = W::column(0);
        auto* name = W::text(c.value("name").toString(), 14, 700);
        name->setWordWrap(true);
        n->addWidget(name);
        const int visits = c.value("visit_count").toInt();
        n->addWidget(W::muted(visits == 0 ? QString("Known client") : QString("Returning client · %1 visit%2").arg(visits).arg(visits == 1 ? "" : "s"), 12));
        h->addLayout(n, 1);
        v->addLayout(h);
        v->addWidget(W::hline());
        const QJsonArray devices = answer.value("devices").toArray();
        if (!devices.isEmpty()) {
            v->addWidget(W::text("DEVICES · click to use", 10, 700, W::mutedColor()));
            int shown = 0;
            for (const QJsonValue& dv : devices) {
                if (++shown > 5) break;
                const QJsonObject d = dv.toObject();
                auto* b = new Clickable;
                b->setToolTip("Use this device");
                auto* rh = new QHBoxLayout(b);
                rh->setContentsMargins(4, 4, 4, 4);
                rh->setSpacing(8);
                rh->addWidget(W::deviceTile(d.value("category").toString(), W::px(30)));
                auto* col = W::column(0);
                const QString model = d.value("model").toString().isEmpty() ? App::get().categoryName(d.value("category").toString())
                                                                            : d.value("model").toString();
                col->addWidget(W::text(model, 13, 600));
                QString sub = d.value("last_problem").toString();
                if (sub.isEmpty()) sub = d.value("serial").toString();
                if (!d.value("last_seen").toString().isEmpty()) sub += (sub.isEmpty() ? "" : ", ") + Fmt::day(d.value("last_seen").toString());
                col->addWidget(W::muted(sub, 11));
                rh->addLayout(col, 1);
                connect(b, &Clickable::clicked, this, [this, d]() { pickDevice(d); });
                v->addWidget(b);
                // Warranty: the last repair was picked up recently enough.
                const QDateTime closed = Fmt::local(d.value("last_closed").toString());
                const int days = d.value("last_warranty").toInt();
                if (closed.isValid() && days > 0 && closed.addDays(days) > QDateTime::currentDateTime())
                    v->addWidget(new Pill(QString("%1 under warranty until %2").arg(d.value("last_number").toString(),
                                                                                    closed.addDays(days).toString("dd/MM")), "amber", true, 11));
            }
        }
        if (!c.value("notes").toString().isEmpty()) {
            v->addSpacing(4);
            v->addWidget(W::text("NOTE", 10, 700, W::mutedColor()));
            auto* note = W::muted(c.value("notes").toString(), 12);
            note->setWordWrap(true);
            v->addWidget(note);
        }
        v->addStretch();
    }
    m_phone->style()->unpolish(m_phone);
    m_phone->style()->polish(m_phone);
    m_side->addWidget(m_sideBody, 1);
}

void NewTicketDialog::pickDevice(const QJsonObject& d)
{
    m_deviceId = d.value("id").toString();
    chooseType(d.value("category").toString().isEmpty() ? QString("other") : d.value("category").toString());
    m_model->setText(d.value("model").toString());
    m_serial->setText(d.value("serial").toString());
    m_problem->setFocus();
}

void NewTicketDialog::addLine(const QString& description, double price)
{
    auto* row = new QWidget;
    row->setAttribute(Qt::WA_TranslucentBackground);
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(8);
    auto* desc = new QLineEdit(description);
    desc->setObjectName("ghostEdit");
    auto* priceEdit = ModernDialog::moneyEdit(row);
    priceEdit->setObjectName("linePrice");
    priceEdit->setFixedWidth(W::px(130));
    priceEdit->setText(price > 0 ? Fmt::money(price, false) : QString());
    priceEdit->setPlaceholderText("price");
    auto* remove = new QPushButton;
    remove->setCursor(Qt::PointingHandCursor);
    remove->setIcon(LineIcons::icon("x", W::mutedColor(), 13));
    remove->setStyleSheet("QPushButton{background:transparent;border:none;padding:2px;min-height:0;min-width:0;}");
    h->addWidget(desc, 1);
    h->addWidget(priceEdit);
    // Centred, so the small button's fixed height doesn't limit the row and clip the text.
    h->addWidget(remove, 0, Qt::AlignVCenter);
    m_lines->insertWidget(m_lines->count() - 1, row);
    Animations::rowIn(row);
    m_rows.append({row, desc, priceEdit});
    connect(priceEdit, &QLineEdit::textChanged, this, &NewTicketDialog::updateTotal);
    connect(remove, &QPushButton::clicked, this, [this, row]() {
        for (int i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].row == row) m_rows.removeAt(i);
        row->hide();
        row->deleteLater();
        updateTotal();
    });
    if (price <= 0) priceEdit->setFocus();
    updateTotal();
}

void NewTicketDialog::updateTotal()
{
    double total = 0;
    for (const LineRow& r : std::as_const(m_rows)) total += ModernDialog::moneyValue(r.price);
    Animations::animateValues(m_total, {total}, [this](const QVector<double>& v) { m_total->setText(Fmt::money(v.value(0))); });
}

void NewTicketDialog::submit()
{
    auto fail = [this](const QString& message) {
        m_error->setText(message);
        m_error->show();
        m_main->setEnabled(true);
    };
    QString digits;
    for (const QChar c : m_phone->text()) if (c.isDigit()) digits += c;
    if (m_clientId.isEmpty() && digits.isEmpty() && App::get().flag("require_phone")) {
        m_phone->setFocus();
        fail("Enter the client's phone number (or turn this rule off in Settings → Workflow).");
        return;
    }
    if (m_model->text().trimmed().isEmpty() && m_problem->text().trimmed().isEmpty()) {
        m_model->setFocus();
        fail("Write at least the model or the problem.");
        return;
    }
    QJsonArray lines;
    double total = 0;
    for (const LineRow& r : std::as_const(m_rows)) {
        if (r.desc->text().trimmed().isEmpty()) continue;
        lines.append(QJsonObject{{"description", r.desc->text().trimmed()}, {"price", ModernDialog::moneyValue(r.price)}});
        total += ModernDialog::moneyValue(r.price);
    }
    if (!m_lineInput->text().trimmed().isEmpty())
        lines.append(QJsonObject{{"description", m_lineInput->text().trimmed()}, {"price", 0}});
    const double advance = ModernDialog::moneyValue(m_advance);
    const double threshold = App::get().setting("advance_threshold", "0").toDouble();
    if (threshold > 0 && total > threshold && advance <= 0) {
        MessageDialog m(MessageDialog::Kind::Question, "No advance?",
                        QString("This repair is estimated at %1. Your rule is to ask for an advance above %2.")
                            .arg(Fmt::money(total), Fmt::money(threshold)), this);
        m.setButtons("Create without advance", "Go back", "check");
        if (m.exec() != QDialog::Accepted) {
            m_advance->setFocus();
            return;
        }
    }
    QStringList acc = m_accessories->selected();
    if (!m_otherItems->text().trimmed().isEmpty()) acc << m_otherItems->text().trimmed();
    QJsonArray accArr;
    for (const QString& a : acc) accArr.append(a);

    QJsonObject client = m_clientId.isEmpty() ? QJsonObject{{"name", m_name->text().trimmed()}, {"phone", m_phone->text().trimmed()}}
                                              : QJsonObject{{"id", m_clientId}};
    QJsonObject device{{"category", m_type}, {"model", m_model->text().trimmed()}, {"serial", m_serial->text().trimmed()}};
    if (!m_deviceId.isEmpty()) device["id"] = m_deviceId;
    QJsonObject body{{"client", client}, {"device", device}, {"problem", m_problem->text().trimmed()},
                     {"condition", m_condition->text().trimmed()}, {"unlock_code", m_unlock->text().trimmed()},
                     {"accessories", accArr}, {"lines", lines},
                     {"due_at", m_dueChoice->currentData().toInt() < 0 ? QString()
                                                                        : Fmt::utc(QDateTime(m_dueDate->date(), m_dueTime->time()))}};
    if (advance > 0) body["advance"] = QJsonObject{{"amount", advance}, {"method", "Cash"}};

    m_main->setEnabled(false);
    m_error->hide();
    App::get().api()->post("/api/v2/tickets", body, this, [this, fail](const Reply& r) {
        if (!r.ok()) {
            fail(r.error());
            return;
        }
        m_created = r.json;
        if (App::get().flag("print_on_receive"))
            Printing::ticketTag(this, m_created);
        accept();
    });
}
