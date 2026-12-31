#include "SettingsPage.h"
#include "Sound.h"

#include "App.h"
#include "Importer.h"
#include "LineIcons.h"
#include "LocalSettings.h"
#include "MainWindow.h"
#include "ModernDialog.h"
#include "SmallDialogs.h"
#include "StyleManager.h"
#include "ToggleSwitch.h"
#include "Widgets.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QUrl>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>

namespace {

Api* api() { return App::get().api(); }

QWidget* section(const QString& title, const QString& subtitle, QWidget* action = nullptr)
{
    auto* w = new QWidget;
    w->setAttribute(Qt::WA_TranslucentBackground);
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    auto* t = W::column(0);
    t->addWidget(W::text(title, 15, 700));
    if (!subtitle.isEmpty()) {
        auto* s = W::muted(subtitle, 12);
        s->setWordWrap(true);
        t->addWidget(s);
    }
    h->addLayout(t, 1);
    if (action) h->addWidget(action, 0, Qt::AlignTop);
    return w;
}

QPushButton* smallIcon(const QString& icon, const QString& tip)
{
    auto* b = new QPushButton;
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(tip);
    b->setIcon(LineIcons::icon(icon, W::mutedColor(), 15));
    b->setStyleSheet("QPushButton{background:transparent;border:none;border-radius:8px;padding:4px;min-height:0;min-width:0;}"
                     "QPushButton:hover{background-color:rgba(127,127,127,0.15);}");
    return b;
}

QWidget* switchRow(const QString& text, bool on, std::function<void(bool)> changed)
{
    auto* w = new QWidget;
    w->setAttribute(Qt::WA_TranslucentBackground);
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 2, 0, 2);
    auto* l = W::text(text, 13);
    l->setWordWrap(true);
    h->addWidget(l, 1);
    auto* sw = new ToggleSwitch;
    sw->setChecked(on);
    QObject::connect(sw, &QCheckBox::toggled, sw, [changed](bool v) { changed(v); });
    h->addWidget(sw);
    return w;
}

QWidget* labeled(const QString& label, QWidget* field)
{
    auto* w = new QWidget;
    w->setAttribute(Qt::WA_TranslucentBackground);
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(5);
    auto* cap = new QLabel(label);
    cap->setObjectName("modalFieldLabel");
    v->addWidget(cap);
    v->addWidget(field);
    return w;
}

const char* kindLabel(const QString& kind)
{
    if (kind == "queue") return "Starting point";
    if (kind == "waiting") return "Waiting";
    if (kind == "ready") return "Ready for pickup";
    if (kind == "cancelled") return "Can't be repaired";
    return "Working on it";
}

} // namespace

SettingsPage::SettingsPage(QWidget* parent) : Page(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);
    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Settings", "pageTitle"));
    titles->addWidget(W::role("Make Fixly work the way your shop works", "pageSub"));
    header->addLayout(titles, 1);
    root->addLayout(header);

    m_tabs = new Segment({"Workflow", "Templates && devices", "Shop && printing", "Data && backups", "Appearance"});
    auto* tabRow = W::row(0);
    tabRow->addWidget(m_tabs);
    tabRow->addStretch();
    root->addLayout(tabRow);
    m_stack = new QStackedWidget;
    root->addWidget(m_stack, 1);

    m_builders = {[this] { return tabWorkflow(); }, [this] { return tabTemplates(); }, [this] { return tabShop(); },
                  [this] { return tabData(); }, [this] { return tabAppearance(); }};
    for (int i = 0; i < m_builders.size(); ++i) m_stack->addWidget(new QWidget);

    connect(m_tabs, &Segment::changed, this, [this](int i) { rebuild(i); });
    connect(&App::get(), &App::configChanged, this, [this]() {
        if (isVisible() && m_stack->currentIndex() != Shop) rebuild(m_stack->currentIndex());
    });
}

void SettingsPage::reload()
{
    const bool admin = App::get().isAdmin();
    for (int i = Workflow; i <= Data; ++i) m_tabs->setItemVisible(i, admin);
    int tab = m_stack->currentIndex();
    if (!admin) tab = Appearance;
    m_tabs->setCurrent(tab);
    rebuild(tab);
}

void SettingsPage::showAppearance()
{
    m_tabs->setCurrent(Appearance);
    rebuild(Appearance);
}

void SettingsPage::rebuild(int tab)
{
    QWidget* old = m_stack->widget(tab);
    QWidget* fresh = m_builders[tab]();
    m_stack->insertWidget(tab, fresh);
    m_stack->removeWidget(old);
    old->hide();
    old->deleteLater();
    m_stack->setCurrentIndex(tab);
}

void SettingsPage::saveSetting(const QString& key, const QString& value)
{
    api()->put("/api/v2/settings", QJsonObject{{key, value}}, this, [this](const Reply& r) {
        if (!r.ok()) Toast::error(this, r.error());
        else App::get().loadBootstrap(this, [](bool, QString) {});
    });
}

// ---------------------------------------------------------------------------

QWidget* SettingsPage::tabWorkflow()
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(14);

    QFrame* st = W::card(16, 6);
    QVBoxLayout* sv = W::cardLayout(st);
    QPushButton* addStage = W::button("Add stage", "add", "plus");
    sv->addWidget(section("Repair stages", "The steps a repair goes through. Used by the ticket list and the board.", addStage));
    sv->addSpacing(4);
    const QJsonArray stages = App::get().stages();
    QStringList keys;
    for (const QJsonValue& v : stages) keys << v.toObject().value("key").toString();
    for (int i = 0; i < stages.size(); ++i) {
        const QJsonObject s = stages[i].toObject();
        auto* row = W::row(8);
        row->addWidget(new Pill(s.value("name").toString(), s.value("tone").toString(), true));
        QString info = kindLabel(s.value("kind").toString());
        if (s.value("pauses_due").toBool()) info += " · pauses the due date";
        row->addWidget(W::muted(info, 12), 1);
        QPushButton* up = smallIcon("up", "Move up");
        QPushButton* down = smallIcon("down", "Move down");
        QPushButton* edit = smallIcon("edit", "Edit");
        QPushButton* del = smallIcon("trash", "Delete");
        up->setEnabled(i > 0);
        down->setEnabled(i < stages.size() - 1);
        for (QPushButton* b : {up, down, edit, del}) row->addWidget(b);
        auto reorder = [this, keys, i](int delta) {
            QStringList k = keys;
            k.swapItemsAt(i, i + delta);
            QJsonArray arr;
            for (const QString& s : k) arr.append(s);
            api()->post("/api/v2/stages/order", QJsonObject{{"keys", arr}}, this, [this](const Reply& r) {
                if (!r.ok()) Toast::error(this, r.error());
                App::get().loadBootstrap(this, [](bool, QString) {});
            });
        };
        connect(up, &QPushButton::clicked, this, [reorder]() { reorder(-1); });
        connect(down, &QPushButton::clicked, this, [reorder]() { reorder(1); });
        connect(edit, &QPushButton::clicked, this, [this, s]() {
            Dialogs::editStage(this, s, [this]() { App::get().loadBootstrap(this, [](bool, QString) {}); });
        });
        connect(del, &QPushButton::clicked, this, [this, s]() {
            if (!Dialogs::confirm(this, "Delete stage?", QString("Delete \"%1\"? Only possible when no ticket uses it.").arg(s.value("name").toString())))
                return;
            api()->del("/api/v2/stages/" + s.value("key").toString(), this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                App::get().loadBootstrap(this, [](bool, QString) {});
            });
        });
        auto* rw = new QWidget;
        rw->setAttribute(Qt::WA_TranslucentBackground);
        rw->setLayout(row);
        rw->setMinimumHeight(W::px(42));
        sv->addWidget(rw);
        sv->addWidget(W::hline());
    }
    sv->addStretch();
    connect(addStage, &QPushButton::clicked, this, [this]() {
        Dialogs::editStage(this, {}, [this]() { App::get().loadBootstrap(this, [](bool, QString) {}); });
    });
    h->addWidget(st, 1);

    QFrame* rules = W::card(16, 8);
    QVBoxLayout* rv = W::cardLayout(rules);
    rv->addWidget(section("Rules", "Saved as soon as you change them."));
    App& a = App::get();
    rv->addWidget(switchRow("Require a phone number on new tickets", a.flag("require_phone"),
                            [this](bool v) { saveSetting("require_phone", v ? "1" : "0"); }));
    rv->addWidget(switchRow("Print the ticket tag when a device is received", a.flag("print_on_receive"),
                            [this](bool v) { saveSetting("print_on_receive", v ? "1" : "0"); }));
    rv->addSpacing(6);
    QLineEdit* threshold = ModernDialog::moneyEdit(rules);
    threshold->setText(a.setting("advance_threshold", "0"));
    auto* warranty = new QSpinBox;
    warranty->setRange(0, 3650);
    warranty->setSuffix(" days");
    warranty->setValue(a.setting("warranty_days", "90").toInt());
    auto* pair = W::row(10);
    pair->addWidget(labeled("Ask for an advance above (0 = never)", threshold), 1);
    pair->addWidget(labeled("Default warranty after pickup", warranty), 1);
    rv->addLayout(pair);
    connect(threshold, &QLineEdit::editingFinished, this, [this, threshold]() {
        saveSetting("advance_threshold", QString::number(ModernDialog::moneyValue(threshold)));
    });
    connect(warranty, &QSpinBox::editingFinished, this, [this, warranty]() { saveSetting("warranty_days", QString::number(warranty->value())); });

    rv->addSpacing(10);
    rv->addWidget(section("Reminders", "When the bell reminds you about a job."));
    auto spin = [&](const QString& key, const QString& fallback, int max, const QString& suffix) {
        auto* sp = new QSpinBox;
        sp->setRange(1, max);
        sp->setSuffix(suffix);
        sp->setValue(a.setting(key, fallback).toInt());
        connect(sp, &QSpinBox::editingFinished, this, [this, sp, key]() { saveSetting(key, QString::number(sp->value())); });
        return sp;
    };
    auto* rem = W::row(10);
    rem->addWidget(labeled("Warn before ready-by", spin("notify_due_hours", "2", 72, " hours")), 1);
    rem->addWidget(labeled("Not picked up after", spin("notify_stale_days", "3", 60, " days")), 1);
    rem->addWidget(labeled("No answer: call again after", spin("call_again_hours", "3", 240, " hours")), 1);
    rv->addLayout(rem);
    rv->addStretch();
    h->addWidget(rules, 1);
    return w;
}

QWidget* SettingsPage::tabTemplates()
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(14);

    QFrame* tc = W::card(16, 6);
    QVBoxLayout* tv = W::cardLayout(tc);
    QPushButton* addT = W::button("Add template", "add", "plus");
    tv->addWidget(section("Repair templates", "Suggested while typing a repair, with the usual price filled in.", addT));
    auto* tlist = new QWidget;
    auto* tl = new QVBoxLayout(tlist);
    tl->setContentsMargins(0, 0, 6, 0);
    tl->setSpacing(2);
    for (const QJsonValue& v : App::get().templates()) {
        const QJsonObject t = v.toObject();
        auto* row = W::row(8);
        row->addWidget(W::icon("wrench", W::mutedColor(), 16));
        row->addWidget(W::text(t.value("name").toString(), 13, 500), 1);
        if (!t.value("category").toString().isEmpty())
            row->addWidget(new Pill(App::get().categoryName(t.value("category").toString()), "neutral", false, 10));
        row->addWidget(W::text(t.value("price").toDouble() > 0 ? Fmt::money(t.value("price").toDouble()) : QString("no price"), 13,
                               600, t.value("price").toDouble() > 0 ? W::textColor() : W::mutedColor()));
        QPushButton* edit = smallIcon("edit", "Edit");
        QPushButton* del = smallIcon("trash", "Delete");
        row->addWidget(edit);
        row->addWidget(del);
        connect(edit, &QPushButton::clicked, this, [this, t]() {
            Dialogs::editTemplate(this, t, [this]() { App::get().loadBootstrap(this, [](bool, QString) {}); });
        });
        connect(del, &QPushButton::clicked, this, [this, t]() {
            if (!Dialogs::confirm(this, "Delete template?", QString("Delete \"%1\"? Tickets that used it are not changed.").arg(t.value("name").toString())))
                return;
            api()->del("/api/v2/templates/" + t.value("id").toString(), this, [this](const Reply&) {
                App::get().loadBootstrap(this, [](bool, QString) {});
            });
        });
        auto* rw = new QWidget;
        rw->setLayout(row);
        rw->setMinimumHeight(W::px(38));
        tl->addWidget(rw);
    }
    tl->addStretch();
    tv->addWidget(W::scroll(tlist), 1);
    connect(addT, &QPushButton::clicked, this, [this]() {
        Dialogs::editTemplate(this, {}, [this]() { App::get().loadBootstrap(this, [](bool, QString) {}); });
    });
    h->addWidget(tc, 1);

    QFrame* dc = W::card(16, 6);
    QVBoxLayout* dv = W::cardLayout(dc);
    QPushButton* addD = W::button("Add device type", "add", "plus");
    dv->addWidget(section("Device types", "Everything you repair. Pinned ones get a quick button on new tickets; the rest are under \"More types…\".", addD));
    auto* dlist = new QWidget;
    auto* dl = new QVBoxLayout(dlist);
    dl->setContentsMargins(0, 0, 6, 0);
    dl->setSpacing(2);
    const QJsonArray cats = App::get().categories();
    QStringList keys;
    for (const QJsonValue& v : cats) keys << v.toObject().value("key").toString();
    for (int i = 0; i < cats.size(); ++i) {
        const QJsonObject c = cats[i].toObject();
        auto* row = W::row(8);
        row->addWidget(W::deviceTile(c.value("key").toString(), W::px(30)));
        row->addWidget(W::text(c.value("name").toString(), 13, 500), 1);
        if (c.value("pinned").toBool()) row->addWidget(new Pill("Quick button", "blue", false, 10));
        QPushButton* up = smallIcon("up", "Move up");
        QPushButton* down = smallIcon("down", "Move down");
        QPushButton* edit = smallIcon("edit", "Edit");
        QPushButton* del = smallIcon("trash", "Delete");
        up->setEnabled(i > 0);
        down->setEnabled(i < cats.size() - 1);
        del->setEnabled(c.value("key").toString() != "other");
        for (QPushButton* b : {up, down, edit, del}) row->addWidget(b);
        auto reorder = [this, keys, i](int delta) {
            QStringList k = keys;
            k.swapItemsAt(i, i + delta);
            QJsonArray arr;
            for (const QString& s : k) arr.append(s);
            api()->post("/api/v2/categories/order", QJsonObject{{"keys", arr}}, this, [this](const Reply&) {
                App::get().loadBootstrap(this, [](bool, QString) {});
            });
        };
        connect(up, &QPushButton::clicked, this, [reorder]() { reorder(-1); });
        connect(down, &QPushButton::clicked, this, [reorder]() { reorder(1); });
        connect(edit, &QPushButton::clicked, this, [this, c]() {
            Dialogs::editCategory(this, c, [this]() { App::get().loadBootstrap(this, [](bool, QString) {}); });
        });
        connect(del, &QPushButton::clicked, this, [this, c]() {
            if (!Dialogs::confirm(this, "Delete device type?", QString("Delete \"%1\"?").arg(c.value("name").toString()))) return;
            api()->del("/api/v2/categories/" + c.value("key").toString(), this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                App::get().loadBootstrap(this, [](bool, QString) {});
            });
        });
        auto* rw = new QWidget;
        rw->setLayout(row);
        rw->setMinimumHeight(W::px(40));
        dl->addWidget(rw);
    }
    dl->addStretch();
    dv->addWidget(W::scroll(dlist), 1);
    connect(addD, &QPushButton::clicked, this, [this]() {
        Dialogs::editCategory(this, {}, [this]() { App::get().loadBootstrap(this, [](bool, QString) {}); });
    });
    h->addWidget(dc, 1);
    return w;
}

QWidget* SettingsPage::tabShop()
{
    App& a = App::get();
    QFrame* c = W::card(18, 10);
    QVBoxLayout* v = W::cardLayout(c);
    v->addWidget(section("Shop details", "Printed at the top of ticket tags and device histories."));
    auto* name = new QLineEdit(a.setting("shop_name"));
    auto* phone = new QLineEdit(a.setting("shop_phone"));
    auto* address = new QLineEdit(a.setting("shop_address"));
    auto* footer = new QPlainTextEdit(a.setting("shop_footer"));
    footer->setFixedHeight(W::px(70));
    auto* r1 = W::row(10);
    r1->addWidget(labeled("Shop name", name), 1);
    r1->addWidget(labeled("Phone", phone), 1);
    v->addLayout(r1);
    v->addWidget(labeled("Address", address));
    v->addWidget(labeled("Message at the bottom of the tag", footer));
    v->addSpacing(6);
    v->addWidget(section("Money and numbering", QString()));
    auto* currency = new QLineEdit(a.setting("currency", "TND"));
    auto* decimals = new QSpinBox;
    decimals->setRange(0, 3);
    decimals->setValue(a.setting("currency_decimals", "3").toInt());
    auto* prefix = new QLineEdit(a.setting("ticket_prefix", "R-"));
    auto* paper = new QComboBox;
    paper->addItem("Receipt printer, 80 mm", "80mm");
    paper->addItem("A5 sheet", "a5");
    paper->setCurrentIndex(qMax(0, paper->findData(a.setting("paper", "80mm"))));
    auto* r2 = W::row(10);
    r2->addWidget(labeled("Currency", currency), 1);
    r2->addWidget(labeled("Decimals", decimals), 1);
    r2->addWidget(labeled("Ticket number prefix", prefix), 1);
    r2->addWidget(labeled("Paper for ticket tags", paper), 1);
    v->addLayout(r2);
    v->addStretch();
    auto* foot = W::row(10);
    foot->addStretch();
    QPushButton* save = W::button("Save", "edit", "check");
    foot->addWidget(save);
    v->addLayout(foot);
    connect(save, &QPushButton::clicked, this, [=]() {
        const QJsonObject body{{"shop_name", name->text()}, {"shop_phone", phone->text()}, {"shop_address", address->text()},
                               {"shop_footer", footer->toPlainText()}, {"currency", currency->text()},
                               {"currency_decimals", QString::number(decimals->value())}, {"ticket_prefix", prefix->text()},
                               {"paper", paper->currentData().toString()}};
        save->setEnabled(false);
        api()->put("/api/v2/settings", body, this, [this, save](const Reply& r) {
            save->setEnabled(true);
            if (!r.ok()) { Toast::error(this, r.error()); return; }
            Toast::show(this, "Shop details saved");
            App::get().loadBootstrap(this, [](bool, QString) {});
        });
    });
    return W::scroll(c);
}

QWidget* SettingsPage::tabData()
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(14);

    QFrame* bc = W::card(16, 8);
    QVBoxLayout* bv = W::cardLayout(bc);
    QPushButton* now = W::quiet("Back up now", "download");
    bv->addWidget(section("Backups", "Fixly copies its database automatically while it is open. To restore one, close Fixly and copy it over fixly.db.", now));
    App& a = App::get();
    auto* interval = new QComboBox;
    for (const auto& p : QList<QPair<QString, int>>{{"Every 6 hours", 6}, {"Every 12 hours", 12}, {"Every day", 24}, {"Every 3 days", 72}, {"Every week", 168}, {"Never", 0}})
        interval->addItem(p.first, p.second);
    interval->setCurrentIndex(qMax(0, interval->findData(a.setting("backup_interval_hours", "24").toInt())));
    auto* keep = new QSpinBox;
    keep->setRange(1, 200);
    keep->setSuffix(" copies");
    keep->setValue(a.setting("backup_keep", "14").toInt());
    auto* r = W::row(10);
    r->addWidget(labeled("How often", interval), 1);
    r->addWidget(labeled("Keep the newest", keep), 1);
    bv->addLayout(r);
    connect(interval, &QComboBox::activated, this, [this, interval]() { saveSetting("backup_interval_hours", QString::number(interval->currentData().toInt())); });
    connect(keep, &QSpinBox::editingFinished, this, [this, keep]() { saveSetting("backup_keep", QString::number(keep->value())); });
    auto* listHost = new QWidget;
    auto* list = new QVBoxLayout(listHost);
    list->setContentsMargins(0, 0, 6, 0);
    list->setSpacing(4);
    bv->addWidget(W::scroll(listHost), 1);
    auto fill = [list](const QJsonObject& s) {
        while (QLayoutItem* item = list->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        const QJsonArray files = s.value("files").toArray();
        if (files.isEmpty()) list->addWidget(W::muted("No backup yet. The first one runs a minute after Fixly starts.", 12));
        for (const QJsonValue& fv : files) {
            const QJsonObject f = fv.toObject();
            auto* row = W::row(8);
            row->addWidget(W::icon("db", W::mutedColor(), 16));
            row->addWidget(W::text(f.value("name").toString(), 12, 500), 1);
            row->addWidget(W::muted(QString("%1 KB · %2").arg(qRound(f.value("size").toDouble() / 1024)).arg(Fmt::when(f.value("modified").toString())), 11));
            list->addLayout(row);
        }
        list->addStretch();
    };
    api()->get("/api/v2/backups", {}, listHost, [fill](const Reply& r) { if (r.ok()) fill(r.json); });
    connect(now, &QPushButton::clicked, this, [this, now, fill]() {
        now->setEnabled(false);
        api()->post("/api/v2/backups", {}, this, [this, now, fill](const Reply& r) {
            now->setEnabled(true);
            if (!r.ok()) { Toast::error(this, r.error()); return; }
            fill(r.json);
            Toast::show(this, "Backup made");
        });
    });
    auto* right = W::column(14);
    QFrame* cc = W::card(16, 8);
    QVBoxLayout* cv = W::cardLayout(cc);
    QPushButton* open = W::quiet("Open folder", "folder");
    cv->addWidget(section("Where your data is", "Everything stays on this computer. Nothing is sent anywhere.", open));
    QLabel* val;
    cv->addWidget(W::factRow("Database", &val));
    val->setText(api()->databasePath());
    val->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cv->addWidget(W::factRow("Backups", &val));
    val->setText(api()->backupDir());
    val->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* hint = W::muted("To move Fixly to another computer, close it and copy this folder. "
                          "Start Fixly with FIXLY_DATA_DIR=<folder> to keep the data somewhere else, "
                          "such as a synced folder or a USB stick.", 11);
    hint->setWordWrap(true);
    cv->addWidget(hint);
    connect(open, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(Api::dataDir()));
    });
    right->addWidget(cc);

    auto* leftCol = W::column(14);
    leftCol->addWidget(bc, 1);
    h->insertLayout(0, leftCol, 1);

    QFrame* ic = W::card(16, 8);
    QVBoxLayout* iv = W::cardLayout(ic);
    iv->addWidget(section("Import from Fixly 1.x", "Copies clients, tickets, repairs, history and accounts from an old fixly.db. "
                                                    "The old file isn't changed, and importing twice doesn't create duplicates."));
    auto* pathRow = W::row(8);
    auto* path = new QLineEdit(Importer::defaultPath());
    QPushButton* browse = W::quiet("Choose…", "folder");
    pathRow->addWidget(path, 1);
    pathRow->addWidget(browse);
    iv->addLayout(pathRow);
    auto* result = W::muted(QString(), 12);
    result->setWordWrap(true);
    iv->addWidget(result);
    auto* ir = W::row(8);
    ir->addStretch();
    QPushButton* import = W::button("Import", "edit", "download");
    ir->addWidget(import);
    iv->addLayout(ir);
    iv->addStretch();
    connect(browse, &QPushButton::clicked, this, [this, path]() {
        const QString f = QFileDialog::getOpenFileName(this, "Fixly 1.x database", path->text(), "Fixly database (*.db);;All files (*)");
        if (!f.isEmpty()) path->setText(f);
    });
    connect(import, &QPushButton::clicked, this, [this, path, result, import]() {
        QString error, summary;
        const QJsonObject data = Importer::readV1(path->text(), &error, &summary);
        if (!error.isEmpty()) { result->setText(error); return; }
        if (!Dialogs::confirm(this, "Import this database?", "Found " + summary + ". Import them into Fixly?", "Import", false))
            return;
        import->setEnabled(false);
        result->setText("Importing…");
        api()->post("/api/v2/import", data, this, [this, result, import](const Reply& r) {
            import->setEnabled(true);
            if (!r.ok()) { result->setText(r.error()); return; }
            result->setText(QString("Done: %1 new clients, %2 tickets, %3 accounts. %4 tickets were already there.")
                                .arg(r.json.value("clients").toInt()).arg(r.json.value("tickets").toInt())
                                .arg(r.json.value("accounts").toInt()).arg(r.json.value("skipped").toInt()));
            Toast::show(this, "Import finished");
        });
    });
    right->addWidget(ic, 1);
    h->addLayout(right, 1);
    return w;
}

QWidget* SettingsPage::tabAppearance()
{
    QFrame* c = W::card(18, 12);
    QVBoxLayout* v = W::cardLayout(c);
    v->addWidget(section("Appearance", "How Fixly looks on this computer."));
    const LocalSettings s = LocalSettings::load();
    auto* theme = new Chips(false);
    theme->add("dark", "Dark", LineIcons::pixmap("eyeoff", W::textColor(), 16));
    theme->add("light", "Light", LineIcons::pixmap("eye", W::textColor(), 16));
    theme->setCurrent(s.colorScheme == "light" ? "light" : "dark");
    v->addWidget(labeled("Theme", theme));
    auto* size = new Chips(false);
    size->add("small", "Small");
    size->add("medium", "Medium");
    size->add("large", "Large");
    size->setCurrent(s.fontSize.isEmpty() ? QString("small") : s.fontSize);
    v->addWidget(labeled("Text size", size));
    v->addWidget(switchRow("Animations (page slides, button glow, counting numbers)", s.animationsEnabled, [](bool on) {
        LocalSettings x = LocalSettings::load();
        x.animationsEnabled = on;
        x.save();
    }));
    v->addWidget(switchRow("Sound for new notifications", s.notificationSound, [](bool on) {
        LocalSettings x = LocalSettings::load();
        x.notificationSound = on;
        x.save();
        if (on) Sound::notify(true);   // let them hear it
    }));
    v->addSpacing(8);
    v->addWidget(section("Your name", QString("History lines and repair reports say %1.").arg(App::get().displayName())));
    auto* acc = W::row(10);
    QPushButton* pw = W::quiet("Change my name", "edit");
    acc->addWidget(pw);
    acc->addStretch();
    v->addLayout(acc);
    v->addStretch();
    auto applyLook = [theme, size]() {
        LocalSettings x = LocalSettings::load();
        x.colorScheme = theme->current();
        x.fontSize = size->current();
        x.save();
        StyleManager::applyToApplication();
        // Colors drawn by the pages themselves need the window rebuilt.
        QTimer::singleShot(0, MainWindow::instance(), []() {
            if (MainWindow::instance()) emit MainWindow::instance()->rebuildRequested();
        });
    };
    connect(theme, &Chips::changed, this, applyLook);
    connect(size, &Chips::changed, this, applyLook);
    connect(pw, &QPushButton::clicked, this, [this]() {
        if (Dialogs::changeMyName(this)) { Toast::show(this, "Name changed"); rebuild(Appearance); }
    });
    return W::scroll(c);
}
