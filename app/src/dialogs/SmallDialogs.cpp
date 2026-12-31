#include "SmallDialogs.h"
#include "Notices.h"

#include "App.h"
#include "LineIcons.h"
#include "MessageDialog.h"
#include "ModernDialog.h"
#include "Printing.h"
#include "ToggleSwitch.h"
#include "Widgets.h"

#include <QBuffer>
#include <QPainter>
#include <QStyle>
#include <QComboBox>
#include <QDateEdit>
#include <QGridLayout>
#include <QImage>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimeEdit>
#include <QTimer>

namespace {

Api* api() { return App::get().api(); }

// Red line under the fields for server answers such as "phone already used".
QLabel* addErrorLine(ModernDialog& d)
{
    auto* l = new QLabel(&d);
    l->setObjectName("modalMatch");
    l->setProperty("bad", true);
    l->setWordWrap(true);
    l->hide();
    d.body()->addWidget(l);
    return l;
}

void showError(QLabel* line, QPushButton* main, const QString& message)
{
    line->setText(message);
    line->show();
    main->setEnabled(true);
}

QLineEdit* field(const QString& text, const QString& placeholder = QString())
{
    auto* e = new QLineEdit(text);
    e->setPlaceholderText(placeholder);
    return e;
}

} // namespace

namespace Dialogs {

bool confirm(QWidget* parent, const QString& title, const QString& text, const QString& action, bool danger)
{
    MessageDialog m(danger ? MessageDialog::Kind::Danger : MessageDialog::Kind::Question, title, text, parent);
    m.setButtons(action, "Cancel", danger ? "trash" : "check");
    return m.exec() == QDialog::Accepted;
}

void info(QWidget* parent, const QString& title, const QString& text)
{
    MessageDialog m(MessageDialog::Kind::Success, title, text, parent);
    m.exec();
}

void error(QWidget* parent, const QString& title, const QString& text)
{
    MessageDialog m(MessageDialog::Kind::Error, title, text, parent);
    m.exec();
}

// ---------------------------------------------------------------------------

bool changeMyName(QWidget* parent)
{
    ModernDialog d(ModernDialog::Look::Card, "user", ModernDialog::Tone::Accent, "Your name",
                   "Shown in the ticket history and on the repair report.", 420, parent);
    auto* name = field(App::get().displayName(), "e.g. Sami");
    d.addField("Name", name);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Save", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        if (name->text().trimmed().isEmpty()) { showError(err, main, "Enter a name."); return; }
        main->setEnabled(false);
        api()->put("/api/v2/users/" + App::get().me().value("id").toString(),
                   QJsonObject{{"display_name", name->text().trimmed()}}, &d, [&, main, err](const Reply& r) {
                       if (!r.ok()) { showError(err, main, r.error()); return; }
                       App::get().loadBootstrap(&d, [&d](bool, QString) { d.accept(); });
                   });
    });
    return d.exec() == QDialog::Accepted;
}

// ---------------------------------------------------------------------------

void editClient(QWidget* parent, const QJsonObject& c, std::function<void(const QJsonObject&)> done)
{
    const bool isNew = c.value("id").toString().isEmpty();
    ModernDialog d(ModernDialog::Look::Card, "user", ModernDialog::Tone::Accent, isNew ? "New client" : "Edit client",
                   isNew ? "Name and phone are enough. The rest is optional." : c.value("name").toString(), 480, parent);
    auto* name = field(c.value("name").toString(), "Full name or company");
    auto* phone = field(c.value("phone").toString(), "Phone number");
    auto* email = field(c.value("email").toString(), "Optional");
    auto* tax = field(c.value("tax_id").toString(), "For companies");
    auto* notes = new QPlainTextEdit(c.value("notes").toString());
    notes->setPlaceholderText("Anything worth remembering: prefers WhatsApp, comes after 18:00…");
    notes->setFixedHeight(W::px(80));
    d.addFieldPair("Name", name, "Phone", phone);
    d.addFieldPair("Email", email, "Tax ID", tax);
    d.addField("Notes", notes);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter(isNew ? "Add client" : "Save", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        const QJsonObject body{{"name", name->text()}, {"phone", phone->text()}, {"email", email->text()},
                               {"tax_id", tax->text()}, {"notes", notes->toPlainText()}};
        main->setEnabled(false);
        auto cb = [&, main, err](const Reply& r) {
            if (!r.ok()) { showError(err, main, r.error()); return; }
            if (done) done(r.json);
            d.accept();
        };
        if (isNew) api()->post("/api/v2/clients", body, &d, cb);
        else api()->put("/api/v2/clients/" + c.value("id").toString(), body, &d, cb);
    });
    d.exec();
}

// ---------------------------------------------------------------------------

void addPayment(QWidget* parent, const QJsonObject& t, std::function<void(const QJsonObject&)> done)
{
    const double left = t.value("total").toDouble() - t.value("paid").toDouble();
    ModernDialog d(ModernDialog::Look::Band, "cash", ModernDialog::Tone::Green, "Add a payment",
                   QString("%1 · left to pay %2").arg(t.value("number").toString(), Fmt::money(qMax(0.0, left))), 420, parent);
    QLineEdit* amount = ModernDialog::moneyEdit(&d, true);
    if (left > 0) amount->setText(Fmt::money(left, false));
    auto* method = new Chips(false);
    for (const QString& m : {QString("Cash"), QString("Card"), QString("Transfer"), QString("Other")}) method->add(m, m);
    method->setCurrent("Cash");
    auto* note = field({}, "Optional, e.g. advance for parts");
    note->setObjectName("ghostEdit");
    d.addRow("Amount", amount);
    d.addRow("Note", note);
    d.body()->addWidget(method);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Save payment", "check", "add");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        main->setEnabled(false);
        api()->post("/api/v2/tickets/" + t.value("id").toString() + "/payments",
                    QJsonObject{{"amount", ModernDialog::moneyValue(amount)}, {"method", method->current()}, {"note", note->text()}}, &d,
                    [&, main, err](const Reply& r) {
                        if (!r.ok()) { showError(err, main, r.error()); return; }
                        if (done) done(r.json);
                        d.accept();
                    });
    });
    d.exec();
}

void payments(QWidget* parent, const QJsonObject& t, std::function<void(const QJsonObject&)> done)
{
    ModernDialog d(ModernDialog::Look::Card, "cash", ModernDialog::Tone::Green, "Payments",
                   QString("%1 · paid %2 of %3").arg(t.value("number").toString(), Fmt::money(t.value("paid").toDouble()),
                                                     Fmt::money(t.value("total").toDouble())), 460, parent);
    const QJsonArray list = t.value("payments").toArray();
    if (list.isEmpty())
        d.body()->addWidget(W::muted("No payments yet.", 13));
    for (const QJsonValue& v : list) {
        const QJsonObject p = v.toObject();
        auto* row = W::row(10);
        row->addWidget(W::icon("cash", Tones::fg("green"), 18));
        auto* col = W::column(0);
        col->addWidget(W::text(Fmt::money(p.value("amount").toDouble()) + " · " + p.value("method").toString(), 13, 600));
        QString sub = Fmt::when(p.value("created_at").toString()) + " · " + p.value("created_by").toString();
        if (!p.value("note").toString().isEmpty()) sub += " · " + p.value("note").toString();
        col->addWidget(W::muted(sub, 11));
        row->addLayout(col, 1);
        if (App::get().isAdmin()) {
            QPushButton* del = W::round("trash", QColor(), "Remove this payment");
            QObject::connect(del, &QPushButton::clicked, &d, [&d, p, done]() {
                if (!confirm(&d, "Remove payment?", QString("Remove the payment of %1? This is written in the history.")
                                                        .arg(Fmt::money(p.value("amount").toDouble())), "Remove"))
                    return;
                api()->del("/api/v2/payments/" + p.value("id").toString(), &d, [&d, done](const Reply& r) {
                    if (!r.ok()) { error(&d, "Not removed", r.error()); return; }
                    if (done) done(r.json);
                    d.accept();
                });
            });
            row->addWidget(del);
        }
        d.body()->addLayout(row);
    }
    QHBoxLayout* footer = d.addCustomFooter();
    footer->addStretch();
    QPushButton* close = d.quietButton("Close");
    QPushButton* add = d.mainButton("Add payment", "plus", "add");
    footer->addWidget(close);
    footer->addWidget(add);
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::reject);
    QObject::connect(add, &QPushButton::clicked, &d, [&d, t, done]() {
        d.hide();
        addPayment(d.parentWidget(), t, done);
        d.accept();
    });
    d.exec();
}

void pickup(QWidget* parent, const QJsonObject& t, std::function<void(const QJsonObject&)> done)
{
    const double left = t.value("total").toDouble() - t.value("paid").toDouble();
    const bool cancelled = App::get().stageKind(t.value("status").toString()) == "cancelled";
    ModernDialog d(ModernDialog::Look::Band, "check", ModernDialog::Tone::Green,
                   cancelled ? "Unrepairable device picked up" : "Device picked up",
                   QString("%1 · %2").arg(t.value("number").toString(), t.value("client_name").toString()), 440, parent);
    QLabel* a; QLabel* b;
    QFrame* strip = d.resultStrip(&a, &b);
    a->setText(left > 0.0005 ? "Left to pay" : "Fully paid");
    b->setText(Fmt::money(qMax(0.0, left)));
    d.body()->addWidget(strip);
    QLineEdit* amount = nullptr;
    Chips* method = nullptr;
    ToggleSwitch* free = nullptr;
    if (left > 0.0005) {
        // Handing it back for nothing (usual for devices that couldn't be repaired).
        auto* freeRow = W::row(10);
        auto* freeText = W::column(0);
        freeText->addWidget(W::text("No charge", 13, 700));
        freeText->addWidget(W::muted(cancelled ? "Unrepaired: the client pays nothing" : "The client pays nothing for this repair", 11));
        freeRow->addLayout(freeText, 1);
        free = new ToggleSwitch;
        free->setChecked(cancelled);
        freeRow->addWidget(free);
        d.body()->addLayout(freeRow);

        amount = ModernDialog::moneyEdit(&d, true);
        amount->setText(Fmt::money(left, false));
        d.addRow("Paid now", amount);
        method = new Chips(false);
        for (const QString& m : {QString("Cash"), QString("Card"), QString("Transfer"), QString("Other")}) method->add(m, m);
        method->setCurrent("Cash");
        d.body()->addWidget(method);
        QLabel* later = W::muted("Set the amount to 0 if the client will pay later. It stays visible in Reports as unpaid.", 11);
        later->setWordWrap(true);
        d.body()->addWidget(later);
        QWidget* payGroup = amount->parentWidget() ? amount->parentWidget()->parentWidget() : nullptr;
        auto apply = [&d, free, method, later, payGroup, a]() {
            const bool isFree = free->isChecked();
            if (payGroup && payGroup != &d) payGroup->setVisible(!isFree);
            method->setVisible(!isFree);
            later->setVisible(!isFree);
            a->setText(isFree ? "Not charged" : "Left to pay");
            d.adjustSize();
        };
        QObject::connect(free, &QCheckBox::toggled, &d, apply);
        apply();
    }
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Picked up, move to the archive", "check", "add");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        QJsonObject body;
        if (free && free->isChecked())
            body["free"] = true;
        else if (amount && ModernDialog::moneyValue(amount) > 0)
            body["payment"] = QJsonObject{{"amount", ModernDialog::moneyValue(amount)}, {"method", method->current()}};
        main->setEnabled(false);
        Notices::get().ownPickup(t.value("id").toString());
        api()->post("/api/v2/tickets/" + t.value("id").toString() + "/pickup", body, &d, [&, main, err](const Reply& r) {
            if (!r.ok()) { showError(err, main, r.error()); return; }
            if (done) done(r.json);
            d.accept();
        });
    });
    d.exec();
}

void editTicket(QWidget* parent, const QJsonObject& t, std::function<void(const QJsonObject&)> done)
{
    ModernDialog d(ModernDialog::Look::Card, "edit", ModernDialog::Tone::Accent, "Edit ticket",
                   t.value("number").toString() + " · every change goes into the history", 560, parent);
    auto* type = new QComboBox;
    for (const QJsonValue& v : App::get().categories()) {
        const QJsonObject c = v.toObject();
        type->addItem(LineIcons::icon(c.value("icon").toString(), W::textColor(), 16), c.value("name").toString(), c.value("key").toString());
    }
    type->setCurrentIndex(qMax(0, type->findData(t.value("category").toString())));
    auto* model = field(t.value("model").toString(), "Brand and model");
    auto* serial = field(t.value("serial").toString(), "Serial or IMEI");
    auto* problem = field(t.value("problem").toString(), "What the client says is wrong");
    auto* condition = field(t.value("condition").toString(), "Scratches, missing screws…");
    auto* unlock = field(t.value("unlock_code").toString(), "PIN, pattern or password");
    QStringList acc;
    for (const QJsonValue& v : t.value("accessories").toArray()) acc << v.toString();
    auto* accessories = field(acc.join(", "), "Charger, case, SIM…");
    auto* dueDate = new QDateEdit;
    dueDate->setCalendarPopup(true);
    dueDate->setDisplayFormat("ddd dd/MM/yyyy");
    auto* dueTime = new QTimeEdit;
    dueTime->setDisplayFormat("HH:mm");
    const QDateTime due = Fmt::local(t.value("due_at").toString());
    dueDate->setDate(due.isValid() ? due.date() : QDate::currentDate().addDays(2));
    dueTime->setTime(due.isValid() ? due.time() : QTime(18, 0));
    auto* warranty = new QSpinBox;
    warranty->setRange(0, 3650);
    warranty->setSuffix(" days");
    warranty->setValue(t.value("warranty_days").toInt());
    auto* hasDue = new ToggleSwitch;
    hasDue->setChecked(due.isValid());
    dueDate->setEnabled(due.isValid());
    dueTime->setEnabled(due.isValid());
    QObject::connect(hasDue, &QCheckBox::toggled, &d, [dueDate, dueTime](bool on) {
        dueDate->setEnabled(on);
        dueTime->setEnabled(on);
    });

    d.addFieldPair("Device type", type, "Warranty after pickup", warranty);
    d.addFieldPair("Model", model, "Serial / IMEI", serial);
    d.addField("Problem", problem);
    d.addFieldPair("Condition", condition, "Unlock code", unlock);
    d.addField("Left with the device", accessories);
    auto* dueRow = W::row(10);
    auto* dueLabel = new QLabel("Promise a ready-by date");
    dueLabel->setObjectName("modalSwitchLabel");
    dueRow->addWidget(dueLabel, 1);
    dueRow->addWidget(hasDue);
    d.body()->addLayout(dueRow);
    d.addFieldPair("Ready by", dueDate, "Time", dueTime);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Save changes", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        QJsonArray accArr;
        for (const QString& s : accessories->text().split(',', Qt::SkipEmptyParts))
            if (!s.trimmed().isEmpty()) accArr.append(s.trimmed());
        const QJsonObject body{{"version", t.value("version").toInt()}, {"category", type->currentData().toString()},
                               {"model", model->text()}, {"serial", serial->text()}, {"problem", problem->text()},
                               {"condition", condition->text()}, {"unlock_code", unlock->text()}, {"accessories", accArr},
                               {"due_at", hasDue->isChecked() ? Fmt::utc(QDateTime(dueDate->date(), dueTime->time())) : QString()},
                               {"warranty_days", warranty->value()}};
        main->setEnabled(false);
        api()->put("/api/v2/tickets/" + t.value("id").toString(), body, &d, [&, main, err](const Reply& r) {
            if (r.status == 409) {
                if (done) done(r.json.value("current").toObject());
                showError(err, main, r.error());
                return;
            }
            if (!r.ok()) { showError(err, main, r.error()); return; }
            if (done) done(r.json);
            d.accept();
        });
    });
    d.exec();
}

void moveStage(QWidget* parent, const QJsonObject& t, const QString& stageKey, std::function<void(const QJsonObject&)> done)
{
    App& app = App::get();
    const QString kind = app.stageKind(stageKey);
    const QString name = app.stageName(stageKey);
    const bool repaired = kind == "ready";
    const bool failed = kind == "cancelled";
    ModernDialog d(ModernDialog::Look::Card, repaired ? "check" : failed ? "x" : "move",
                   repaired ? ModernDialog::Tone::Green : failed ? ModernDialog::Tone::Red : ModernDialog::Tone::Accent,
                   repaired ? QString("Mark as repaired") : failed ? QString("Mark as unrepairable") : QString("Move to %1").arg(name),
                   QString("%1 · %2").arg(t.value("number").toString(),
                                          t.value("model").toString().isEmpty() ? app.categoryName(t.value("category").toString())
                                                                                : t.value("model").toString()),
                   480, parent);
    auto* steps = W::row(8);
    const QString from = t.value("status").toString();
    steps->addWidget(new Pill(app.stageName(from), app.stageTone(from), true));
    steps->addWidget(W::icon("move", W::mutedColor(), 16));
    steps->addWidget(new Pill(name, app.stageTone(stageKey), true));
    steps->addStretch();
    d.body()->addLayout(steps);
    auto* note = new QPlainTextEdit;
    note->setPlaceholderText(repaired ? "What did you repair? Parts replaced, tests done…"
                             : failed ? "Why can't it be repaired? What did you find?"
                                      : "What did you do or find at this step? (optional)");
    note->setFixedHeight(W::px(110));
    d.addField("Notes for the repair report", note);
    d.body()->addWidget(W::muted("These notes are printed in the repair report you can give to the client.", 11));
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter(repaired ? "Mark repaired" : failed ? "Mark unrepairable" : "Move",
                                    repaired ? "check" : failed ? "x" : "move", repaired ? "add" : failed ? "delete" : "edit");
    QJsonObject updated;
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        main->setEnabled(false);
        api()->post("/api/v2/tickets/" + t.value("id").toString() + "/status",
                    QJsonObject{{"status", stageKey}, {"note", note->toPlainText().trimmed()}}, &d,
                    [&, main, err](const Reply& r) {
                        if (!r.ok()) { showError(err, main, r.error()); return; }
                        updated = r.json;
                        d.accept();
                    });
    });
    QTimer::singleShot(0, note, qOverload<>(&QWidget::setFocus));
    if (d.exec() != QDialog::Accepted) return;
    if (done) done(updated);
    if (repaired || failed) {
        MessageDialog m(MessageDialog::Kind::Question, "Print the repair report?",
                        "It lists every stage with its time and your notes, ready to give to the client. "
                        "You can also print it later from the ticket or the archive.", parent);
        m.setButtons("Print report", "Not now", "printer");
        if (m.exec() == QDialog::Accepted)
            Printing::repairReport(parent, updated);
    }
}

void contactClient(QWidget* parent, const QJsonObject& t, std::function<void(const QJsonObject&)> done)
{
    const QString phone = t.value("client_phone").toString();
    ModernDialog d(ModernDialog::Look::Card, "phonecall", ModernDialog::Tone::Accent, "Called the client",
                   QString("%1 · %2%3").arg(t.value("number").toString(), t.value("client_name").toString(),
                                            phone.isEmpty() ? QString() : "  ·  " + Fmt::phone(phone)),
                   460, parent);
    auto* result = new Chips(false);
    result->add("will_come", "They'll come");
    result->add("no_answer", "No answer");
    result->setCurrent("will_come");
    d.addField("How did it go?", result);

    // When they said they'd come.
    auto* whenBox = new QWidget;
    auto* wh = new QHBoxLayout(whenBox);
    wh->setContentsMargins(0, 0, 0, 0);
    wh->setSpacing(8);
    auto* day = new QComboBox;
    day->addItem("Today", 0);
    day->addItem("Tomorrow", 1);
    day->addItem("In 2 days", 2);
    day->addItem("In 3 days", 3);
    day->addItem("Pick a date…", 99);
    const QTime now = QTime::currentTime();
    day->setCurrentIndex(now.hour() >= 17 ? 1 : 0);
    auto* date = new QDateEdit(QDate::currentDate().addDays(1));
    date->setCalendarPopup(true);
    date->setDisplayFormat("ddd dd/MM/yyyy");
    date->setMinimumDate(QDate::currentDate());
    date->hide();
    auto* time = new QTimeEdit(now.hour() >= 17 || now.hour() < 15 ? QTime(17, 0) : QTime(now.hour() + 2, 0));
    time->setDisplayFormat("HH:mm");
    time->setMinimumWidth(W::px(130));
    wh->addWidget(day, 1);
    wh->addWidget(date, 1);
    wh->addWidget(time);
    QObject::connect(day, &QComboBox::currentIndexChanged, &d, [day, date]() { date->setVisible(day->currentData().toInt() == 99); });
    d.addField("When will they come?", whenBox);
    QLabel* whenField = nullptr;
    for (QLabel* l : d.findChildren<QLabel*>("modalFieldLabel"))
        if (l->text() == QLatin1String("When will they come?")) whenField = l;

    const int again = App::get().setting("call_again_hours", "3").toInt();
    QLabel* hint = W::muted(QString("Fixly reminds you to call again in %1 hour%2.").arg(again).arg(again == 1 ? "" : "s"), 11);
    hint->hide();
    d.body()->addWidget(hint);
    auto* note = new QLineEdit;
    note->setPlaceholderText("Anything they said (optional)");
    d.addField("Note", note);

    QObject::connect(result, &Chips::changed, &d, [&, whenBox, whenField, hint]() {
        const bool come = result->current() == "will_come";
        whenBox->setVisible(come);
        if (whenField) whenField->setVisible(come);
        hint->setVisible(!come);
        d.adjustSize();
    });
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Save", "check", "edit");
    QJsonObject updated;
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        QJsonObject body{{"result", result->current()}, {"note", note->text().trimmed()}};
        if (result->current() == "will_come") {
            const int choice = day->currentData().toInt();
            const QDate on = choice == 99 ? date->date() : QDate::currentDate().addDays(choice);
            const QDateTime at(on, time->time());
            if (at < QDateTime::currentDateTime().addSecs(-300)) { showError(err, main, "That time has already passed."); return; }
            body["pickup_at"] = Fmt::utc(at);
        }
        main->setEnabled(false);
        api()->post("/api/v2/tickets/" + t.value("id").toString() + "/contact", body, &d, [&, main, err](const Reply& r) {
            if (!r.ok()) { showError(err, main, r.error()); return; }
            updated = r.json;
            d.accept();
        });
    });
    if (d.exec() == QDialog::Accepted && done) done(updated);
}

void addNote(QWidget* parent, const QJsonObject& t, std::function<void()> done)
{
    ModernDialog d(ModernDialog::Look::Card, "note", ModernDialog::Tone::Accent, "Add a note",
                   QString("%1 · %2").arg(t.value("number").toString(),
                                          t.value("model").toString().isEmpty() ? App::get().categoryName(t.value("category").toString())
                                                                                : t.value("model").toString()),
                   460, parent);
    auto* note = new QPlainTextEdit;
    note->setPlaceholderText("What did you do or find? Tests, parts ordered, what the client said…");
    note->setFixedHeight(W::px(120));
    d.addField("Note", note);
    d.body()->addWidget(W::muted("Notes show in the ticket history and in the repair report.", 11));
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Save note", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        const QString text = note->toPlainText().trimmed();
        if (text.isEmpty()) { showError(err, main, "Write the note first."); return; }
        main->setEnabled(false);
        api()->post("/api/v2/tickets/" + t.value("id").toString() + "/notes", QJsonObject{{"text", text}}, &d,
                    [&, main, err](const Reply& r) {
                        if (!r.ok()) { showError(err, main, r.error()); return; }
                        d.accept();
                    });
    });
    QTimer::singleShot(0, note, qOverload<>(&QWidget::setFocus));
    if (d.exec() == QDialog::Accepted && done) done();
}

void editLinePrice(QWidget* parent, const QJsonObject& l, std::function<void(const QJsonObject&)> done)
{
    ModernDialog d(ModernDialog::Look::Band, "wrench", ModernDialog::Tone::Accent, "Edit repair", QString(), 400, parent);
    auto* desc = field(l.value("description").toString());
    desc->setObjectName("ghostEdit");
    QLineEdit* price = ModernDialog::moneyEdit(&d);
    price->setText(Fmt::money(l.value("price").toDouble(), false));
    d.addRow("Repair", desc);
    d.addRow("Price", price);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter("Save", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        main->setEnabled(false);
        api()->put("/api/v2/lines/" + l.value("id").toString(),
                   QJsonObject{{"description", desc->text()}, {"price", ModernDialog::moneyValue(price)}}, &d,
                   [&, main, err](const Reply& r) {
                       if (!r.ok()) { showError(err, main, r.error()); return; }
                       if (done) done(r.json);
                       d.accept();
                   });
    });
    d.exec();
}

// ---------------------------------------------------------------------------

void editStage(QWidget* parent, const QJsonObject& s, std::function<void()> done)
{
    const bool isNew = s.value("key").toString().isEmpty();
    ModernDialog d(ModernDialog::Look::Card, "tag", ModernDialog::Tone::Accent, isNew ? "New stage" : "Edit stage",
                   "Stages are the steps a repair goes through.", 460, parent);
    auto* name = field(s.value("name").toString(), "e.g. Diagnosing");
    d.addField("Name", name);
    auto* tone = new Chips(false);
    for (const QString& t : Tones::all()) {
        QPixmap dot(14, 14);
        dot.fill(Qt::transparent);
        QPainter p(&dot);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(Tones::fg(t));
        p.drawEllipse(1, 1, 12, 12);
        p.end();
        tone->add(t, Tones::label(t), dot);
    }
    tone->setCurrent(s.value("tone").toString().isEmpty() ? QString("blue") : s.value("tone").toString());
    d.addField("Color", tone);
    auto* kind = new QComboBox;
    kind->addItem("Starting point (new tickets start here)", "queue");
    kind->addItem("Working on it", "active");
    kind->addItem("Waiting (parts, client answer…)", "waiting");
    kind->addItem("Ready for pickup", "ready");
    kind->addItem("Can't be repaired", "cancelled");
    kind->setCurrentIndex(qMax(0, kind->findData(s.value("kind").toString().isEmpty() ? QString("active") : s.value("kind").toString())));
    d.addField("What it means", kind);
    auto* pauses = new ToggleSwitch;
    pauses->setChecked(s.value("pauses_due").toBool());
    auto* row = W::row(10);
    auto* lbl = new QLabel("Pause the due date while a ticket is here");
    lbl->setObjectName("modalSwitchLabel");
    row->addWidget(lbl, 1);
    row->addWidget(pauses);
    d.body()->addLayout(row);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter(isNew ? "Add stage" : "Save", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        const QJsonObject body{{"name", name->text()}, {"tone", tone->current()}, {"kind", kind->currentData().toString()},
                               {"pauses_due", pauses->isChecked()}};
        main->setEnabled(false);
        auto cb = [&, main, err](const Reply& r) {
            if (!r.ok()) { showError(err, main, r.error()); return; }
            if (done) done();
            d.accept();
        };
        if (isNew) api()->post("/api/v2/stages", body, &d, cb);
        else api()->put("/api/v2/stages/" + s.value("key").toString(), body, &d, cb);
    });
    d.exec();
}

void editCategory(QWidget* parent, const QJsonObject& c, std::function<void()> done)
{
    const bool isNew = c.value("key").toString().isEmpty();
    ModernDialog d(ModernDialog::Look::Card, "chip", ModernDialog::Tone::Accent, isNew ? "New device type" : "Edit device type",
                   "Anything you repair: boards, speakers, scooters, tools…", 520, parent);
    auto* name = field(c.value("name").toString(), "e.g. Electric scooter");
    d.addField("Name", name);
    const QStringList icons{"phone", "tablet", "laptop", "desktop", "tv", "console", "gamepad", "board", "chip",
                            "speaker", "headphones", "amplifier", "watch", "camera", "printer", "power", "battery",
                            "router", "appliance", "drone", "cable", "tools", "box", "cup"};
    auto* grid = new QGridLayout;
    grid->setSpacing(6);
    QList<QPushButton*> buttons;
    QString chosen = c.value("icon").toString().isEmpty() ? QString("chip") : c.value("icon").toString();
    for (int i = 0; i < icons.size(); ++i) {
        auto* b = new QPushButton;
        b->setObjectName("iconChoice");
        b->setCheckable(true);
        b->setChecked(icons[i] == chosen);
        b->setFixedSize(W::px(46), W::px(46));
        b->setIcon(LineIcons::icon(icons[i], W::textColor(), 24));
        b->setIconSize(QSize(24, 24));
        b->setToolTip(icons[i]);
        b->setCursor(Qt::PointingHandCursor);
        QObject::connect(b, &QPushButton::clicked, &d, [&buttons, b, &chosen, icon = icons[i]]() {
            for (QPushButton* o : buttons) o->setChecked(o == b);
            chosen = icon;
        });
        buttons << b;
        grid->addWidget(b, i / 8, i % 8);
    }
    auto* cap = new QLabel("Icon");
    cap->setObjectName("modalFieldLabel");
    d.body()->addWidget(cap);
    d.body()->addLayout(grid);
    auto* pinned = new ToggleSwitch;
    pinned->setChecked(c.value("pinned").toBool());
    auto* row = W::row(10);
    auto* lbl = new QLabel("Show as a quick button on new tickets");
    lbl->setObjectName("modalSwitchLabel");
    row->addWidget(lbl, 1);
    row->addWidget(pinned);
    d.body()->addLayout(row);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter(isNew ? "Add device type" : "Save", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        const QJsonObject body{{"name", name->text()}, {"icon", chosen}, {"pinned", pinned->isChecked()}};
        main->setEnabled(false);
        auto cb = [&, main, err](const Reply& r) {
            if (!r.ok()) { showError(err, main, r.error()); return; }
            if (done) done();
            d.accept();
        };
        if (isNew) api()->post("/api/v2/categories", body, &d, cb);
        else api()->put("/api/v2/categories/" + c.value("key").toString(), body, &d, cb);
    });
    d.exec();
}

void editTemplate(QWidget* parent, const QJsonObject& t, std::function<void()> done)
{
    const bool isNew = t.value("id").toString().isEmpty();
    ModernDialog d(ModernDialog::Look::Band, "wrench", ModernDialog::Tone::Accent, isNew ? "New repair template" : "Edit template",
                   "Suggested while typing a repair, with its usual price.", 440, parent);
    auto* name = field(t.value("name").toString(), "e.g. Screen replacement");
    name->setObjectName("ghostEdit");
    QLineEdit* price = ModernDialog::moneyEdit(&d);
    price->setText(Fmt::money(t.value("price").toDouble(), false));
    auto* type = new QComboBox;
    type->addItem("Any device", "");
    for (const QJsonValue& v : App::get().categories())
        type->addItem(v.toObject().value("name").toString(), v.toObject().value("key").toString());
    type->setCurrentIndex(qMax(0, type->findData(t.value("category").toString())));
    d.addRow("Repair", name);
    d.addRow("Usual price", price);
    d.addRow("For", type);
    QLabel* err = addErrorLine(d);
    QPushButton* main = d.addFooter(isNew ? "Add template" : "Save", "check", "edit");
    QObject::connect(main, &QPushButton::clicked, &d, [&, main, err]() {
        const QJsonObject body{{"name", name->text()}, {"price", ModernDialog::moneyValue(price)}, {"category", type->currentData().toString()}};
        main->setEnabled(false);
        auto cb = [&, main, err](const Reply& r) {
            if (!r.ok()) { showError(err, main, r.error()); return; }
            if (done) done();
            d.accept();
        };
        if (isNew) api()->post("/api/v2/templates", body, &d, cb);
        else api()->put("/api/v2/templates/" + t.value("id").toString(), body, &d, cb);
    });
    d.exec();
}

// ---------------------------------------------------------------------------

void showPhoto(QWidget* parent, const QJsonObject& photo, const QJsonObject& ticket,
               std::function<void(const QJsonObject&)> changed)
{
    ModernDialog d(ModernDialog::Look::Card, "image", ModernDialog::Tone::Accent,
                   photo.value("caption").toString().isEmpty() ? QString("Photo") : photo.value("caption").toString(),
                   QString("%1 · %2 · %3").arg(ticket.value("number").toString(), Fmt::when(photo.value("created_at").toString()),
                                               photo.value("created_by").toString()), 760, parent);
    auto* image = new QLabel("Loading…");
    image->setAlignment(Qt::AlignCenter);
    image->setMinimumSize(700, 460);
    d.body()->addWidget(image);
    api()->get("/api/v2/photos/" + photo.value("id").toString(), {}, &d, [image](const Reply& r) {
        QImage img;
        if (!r.ok() || !img.loadFromData(r.raw)) { image->setText("This photo can't be shown."); return; }
        image->setPixmap(QPixmap::fromImage(img).scaled(700, 460, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    });
    QHBoxLayout* footer = d.addCustomFooter();
    QPushButton* del = d.quietButton("Delete photo", "trash");
    footer->addWidget(del);
    footer->addStretch();
    QPushButton* close = d.mainButton("Close", "check", "edit");
    footer->addWidget(close);
    QObject::connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    QObject::connect(del, &QPushButton::clicked, &d, [&d, photo, changed]() {
        if (!confirm(&d, "Delete photo?", "The photo is removed from this ticket.", "Delete")) return;
        api()->del("/api/v2/photos/" + photo.value("id").toString(), &d, [&d, changed](const Reply& r) {
            if (!r.ok()) { error(&d, "Not deleted", r.error()); return; }
            if (changed) changed(r.json);
            d.accept();
        });
    });
    d.exec();
}

} // namespace Dialogs
