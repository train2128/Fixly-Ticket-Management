#include "BoardPage.h"

#include "App.h"
#include "ElidedLabel.h"
#include "LineIcons.h"
#include "SmallDialogs.h"
#include "StyleManager.h"
#include "Widgets.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>

namespace {

const char* kMime = "application/x-fixly-ticket";

QString firstStage(const QString& kind)
{
    for (const QJsonValue& v : App::get().stages())
        if (v.toObject().value("kind").toString() == kind) return v.toObject().value("key").toString();
    return QString();
}

QStringList stagesOfKind(const QString& kind)
{
    QStringList r;
    for (const QJsonValue& v : App::get().stages())
        if (v.toObject().value("kind").toString() == kind) r << v.toObject().value("key").toString();
    return r;
}

QString modelOf(const QJsonObject& t)
{
    const QString m = t.value("model").toString();
    return m.isEmpty() ? App::get().categoryName(t.value("category").toString()) : m;
}

// "12 min", "3 h", "2 d"
QString span(const QString& isoUtc)
{
    const QDateTime d = Fmt::local(isoUtc);
    if (!d.isValid()) return QString();
    const qint64 s = qMax<qint64>(60, d.secsTo(QDateTime::currentDateTime()));
    if (s < 3600) return QString("%1 min").arg(s / 60);
    if (s < 86400) return QString("%1 h").arg(s / 3600);
    return QString("%1 d").arg(s / 86400);
}

qint64 spanDays(const QString& isoUtc)
{
    const QDateTime d = Fmt::local(isoUtc);
    return d.isValid() ? d.secsTo(QDateTime::currentDateTime()) / 86400 : 0;
}

// When the ticket entered its current stage.
QString stageSince(const QJsonObject& full)
{
    for (const QJsonValue& v : full.value("history").toArray()) {
        const QJsonObject h = v.toObject();
        if (h.value("action").toString() == "status") return h.value("at").toString();
    }
    return full.value("received_at").toString();
}

// The newest written note: a plain note or the note given with a stage move.
QJsonObject lastNote(const QJsonObject& full)
{
    for (const QJsonValue& v : full.value("history").toArray()) {
        const QJsonObject h = v.toObject();
        const QString a = h.value("action").toString();
        QString text;
        if (a == "note") text = h.value("details").toString();
        else if (a == "status") text = h.value("note").toString();
        if (!text.trimmed().isEmpty()) return {{"text", text.trimmed()}, {"at", h.value("at").toString()}};
    }
    return {};
}

Pill* duePill(const QJsonObject& t, int size = 11)
{
    const QString due = t.value("due_at").toString();
    QString tone = "neutral";
    if (App::get().isOverdue(t)) tone = "red";
    else if (!due.isEmpty() && Fmt::local(due).date() == QDate::currentDate()) tone = "amber";
    return new Pill(due.isEmpty() ? QString("No date") : Fmt::due(t), tone, false, size);
}

QLabel* elided(const QString& text, int size, int weight, const QColor& color)
{
    auto* l = new ElidedLabel(text);
    l->setStyleSheet(QString("QLabel{font-size:%1px;font-weight:%2;color:%3;background:transparent;border:none;padding:0;}")
                         .arg(W::px(size)).arg(weight).arg(color.name(QColor::HexArgb)));
    l->setMinimumWidth(W::px(40));
    return l;
}

// A ticket that can be dragged to another list. Click opens it; right-click moves it.
class Draggable : public QFrame {
public:
    Draggable(const QJsonObject& t, bool hover, std::function<void(const QString&)> move)
        : m_t(t), m_hoverPaint(hover), m_move(std::move(move))
    {
        setCursor(Qt::PointingHandCursor);
        setToolTip("Click to open · drag to move · right-click for all stages");
    }

protected:
    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton) m_press = e->position().toPoint();
        QFrame::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (!(e->buttons() & Qt::LeftButton) || (e->position().toPoint() - m_press).manhattanLength() < QApplication::startDragDistance())
            return;
        auto* drag = new QDrag(this);
        auto* mime = new QMimeData;
        mime->setData(kMime, m_t.value("id").toString().toUtf8());
        drag->setMimeData(mime);
        QPixmap px = grab();
        qreal scale = 1.0;
        if (px.width() / px.devicePixelRatio() > W::px(380)) scale = W::px(380) / (px.width() / px.devicePixelRatio());
        const QSize size = (QSizeF(px.size()) / px.devicePixelRatio() * scale).toSize();
        QPixmap faded(size * px.devicePixelRatio());
        faded.setDevicePixelRatio(px.devicePixelRatio());
        faded.fill(Qt::transparent);
        QPainter p(&faded);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(0.9);
        p.drawPixmap(QRect(QPoint(0, 0), size), px);
        p.end();
        drag->setPixmap(faded);
        drag->setHotSpot(m_press * scale);
        drag->exec(Qt::MoveAction);
        m_dragged = true;
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton && !m_dragged && rect().contains(e->position().toPoint()))
            Nav::openTicket(m_t.value("id").toString());
        m_dragged = false;
        QFrame::mouseReleaseEvent(e);
    }
    void contextMenuEvent(QContextMenuEvent* e) override
    {
        QMenu menu(this);
        menu.addAction(LineIcons::icon("receipt", W::textColor(), 16), "Open ticket", [this]() { Nav::openTicket(m_t.value("id").toString()); });
        menu.addSeparator();
        const QString current = m_t.value("status").toString();
        for (const QJsonValue& v : App::get().stages()) {
            const QJsonObject s = v.toObject();
            const QString key = s.value("key").toString();
            if (key == current) continue;
            menu.addAction(LineIcons::icon("move", Tones::fg(s.value("tone").toString()), 16), "Move to " + s.value("name").toString(),
                           [this, key]() { m_move(key); });
        }
        menu.exec(e->globalPos());
    }
    void enterEvent(QEnterEvent* e) override { m_hover = true; update(); QFrame::enterEvent(e); }
    void leaveEvent(QEvent* e) override { m_hover = false; update(); QFrame::leaveEvent(e); }
    void paintEvent(QPaintEvent* e) override
    {
        QFrame::paintEvent(e);
        if (!m_hoverPaint || !m_hover) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
        p.setBrush(light ? QColor(120, 90, 50, 18) : QColor(255, 255, 255, 14));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
    }

private:
    QJsonObject m_t;
    bool m_hoverPaint;
    std::function<void(const QString&)> m_move;
    QPoint m_press;
    bool m_dragged = false;
    bool m_hover = false;
};

// An area that accepts dropped tickets and moves them to its stage.
class DropZone : public QFrame {
public:
    DropZone(const QString& stage, std::function<void(const QString&, const QString&)> onDrop)
        : m_stage(stage), m_onDrop(std::move(onDrop))
    {
        setAcceptDrops(!stage.isEmpty());
    }

protected:
    void dragEnterEvent(QDragEnterEvent* e) override
    {
        if (!e->mimeData()->hasFormat(kMime)) return;
        e->acceptProposedAction();
        setHighlight(true);
    }
    void dragLeaveEvent(QDragLeaveEvent*) override { setHighlight(false); }
    void dropEvent(QDropEvent* e) override
    {
        setHighlight(false);
        e->acceptProposedAction();
        const QString id = QString::fromUtf8(e->mimeData()->data(kMime));
        const QString stage = m_stage;
        auto cb = m_onDrop;
        // Leave the drag loop before opening the notes window.
        QMetaObject::invokeMethod(this, [cb, id, stage]() { cb(id, stage); }, Qt::QueuedConnection);
    }

private:
    void setHighlight(bool on)
    {
        setProperty("dropTarget", on);
        style()->unpolish(this);
        style()->polish(this);
    }
    QString m_stage;
    std::function<void(const QString&, const QString&)> m_onDrop;
};

QScrollArea* plainScroll(QWidget* content)
{
    QScrollArea* s = W::scroll(content);
    s->setObjectName("boardScroll");
    s->setAcceptDrops(false);
    s->viewport()->setAcceptDrops(false);
    content->setAcceptDrops(false);
    s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return s;
}

void clearLayout(QLayout* l)
{
    while (QLayoutItem* item = l->takeAt(0)) {
        if (item->widget()) W::discard(item->widget());
        else if (item->layout()) clearLayout(item->layout());
        delete item;
    }
}

} // namespace

BoardPage::BoardPage(QWidget* parent) : Page(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(14);

    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Repair board", "pageTitle"));
    titles->addWidget(W::role("What's on the bench now, and everything around it.", "pageSub"));
    header->addLayout(titles, 1);
    m_search = W::search("Search client, device, number…");
    m_search->setFixedWidth(W::px(300));
    header->addWidget(m_search, 0, Qt::AlignVCenter);
    QPushButton* add = W::button("New Ticket", "add", "plus");
    header->addWidget(add, 0, Qt::AlignVCenter);
    root->addLayout(header);

    auto* body = W::row(16);

    // The bench: drop a job here to start working on it.
    auto* bench = new DropZone(firstStage("active"), [this](const QString& id, const QString& stage) { moveById(id, stage); });
    bench->setObjectName("benchZone");
    bench->setStyleSheet("QFrame#benchZone{background:transparent;border:1.5px solid transparent;border-radius:16px;}");
    auto* bv = new QVBoxLayout(bench);
    bv->setContentsMargins(0, 0, 0, 0);
    bv->setSpacing(10);
    m_benchTitle = W::text("ON THE BENCH", 11, 800, Tones::fg("blue"));
    bv->addWidget(m_benchTitle);
    auto* benchHost = new QWidget;
    m_bench = new QVBoxLayout(benchHost);
    m_bench->setContentsMargins(2, 2, 6, 6);
    m_bench->setSpacing(14);
    bv->addWidget(plainScroll(benchHost), 1);
    body->addWidget(bench, 1);

    // Next up, Waiting, To pick up.
    auto* sideHost = new QWidget;
    m_side = new QVBoxLayout(sideHost);
    m_side->setContentsMargins(0, 0, 4, 0);
    m_side->setSpacing(12);
    QScrollArea* sideScroll = plainScroll(sideHost);
    sideScroll->setFixedWidth(W::px(390));
    body->addWidget(sideScroll);
    root->addLayout(body, 1);

    connect(m_search, &QLineEdit::textChanged, this, &BoardPage::render);
    connect(add, &QPushButton::clicked, this, []() { Nav::newTicket(); });
    connect(&App::get(), &App::configChanged, this, &BoardPage::markDirty);
}

void BoardPage::reload()
{
    QUrlQuery q;
    q.addQueryItem("view", "open");
    const int request = ++m_request;
    App::get().api()->get("/api/v2/tickets", q, this, [this, request](const Reply& r) {
        if (request != m_request || !r.ok()) return;
        m_tickets = r.json.value("items").toArray();
        // The bench and waiting jobs show repairs, notes and time in stage: load them in full.
        QStringList ids;
        for (const QJsonValue& v : std::as_const(m_tickets)) {
            const QString kind = App::get().stageKind(v.toObject().value("status").toString());
            if (kind == "active" || kind == "waiting") ids << v.toObject().value("id").toString();
        }
        if (ids.isEmpty()) { m_details.clear(); render(); return; }
        auto details = std::make_shared<QHash<QString, QJsonObject>>();
        auto left = std::make_shared<int>(ids.size());
        for (const QString& id : ids) {
            App::get().api()->get("/api/v2/tickets/" + id, {}, this, [this, request, id, details, left](const Reply& d) {
                if (request != m_request) return;
                if (d.ok()) details->insert(id, d.json);
                if (--*left == 0) {
                    m_details = *details;
                    render();
                }
            });
        }
    });
}

QJsonObject BoardPage::summary(const QString& id) const
{
    for (const QJsonValue& v : m_tickets)
        if (v.toObject().value("id").toString() == id) return v.toObject();
    return {};
}

void BoardPage::render()
{
    clearLayout(m_bench);
    clearLayout(m_side);

    const QString q = m_search->text().trimmed();
    auto matches = [&](const QJsonObject& t) {
        if (q.isEmpty()) return true;
        for (const char* k : {"number", "model", "serial", "client_name", "client_phone", "problem"})
            if (t.value(k).toString().contains(q, Qt::CaseInsensitive)) return true;
        return false;
    };
    QList<QJsonObject> bench, next, waiting, pickup;
    for (const QJsonValue& v : std::as_const(m_tickets)) {
        const QJsonObject t = v.toObject();
        if (!matches(t)) continue;
        const QString kind = App::get().stageKind(t.value("status").toString());
        if (kind == "active") bench << t;
        else if (kind == "waiting") waiting << t;
        else if (kind == "ready" || kind == "cancelled") pickup << t;
        else next << t;
    }
    // Oldest first in the queue; newest results first at the counter.
    auto byReceived = [](const QJsonObject& a, const QJsonObject& b) { return a.value("received_at").toString() < b.value("received_at").toString(); };
    std::sort(next.begin(), next.end(), byReceived);
    std::sort(bench.begin(), bench.end(), byReceived);
    std::sort(pickup.begin(), pickup.end(), [](const QJsonObject& a, const QJsonObject& b) {
        return a.value("updated_at").toString() > b.value("updated_at").toString();
    });

    m_benchTitle->setText(QString("ON THE BENCH  ·  %1").arg(bench.size()));
    for (const QJsonObject& t : bench) m_bench->addWidget(benchCard(t));
    if (bench.isEmpty()) {
        auto* empty = new QFrame;
        empty->setObjectName("benchEmpty");
        empty->setStyleSheet(QString("QFrame#benchEmpty{background:transparent;border:1.5px dashed %1;border-radius:14px;}")
                                 .arg(W::lineColor().name(QColor::HexArgb)));
        auto* ev = new QVBoxLayout(empty);
        ev->setContentsMargins(20, 34, 20, 34);
        ev->setSpacing(6);
        auto* a = W::text(q.isEmpty() ? "The bench is free" : "Nothing on the bench matches", 15, 700, W::mutedColor());
        a->setAlignment(Qt::AlignCenter);
        auto* b = W::muted("Press ▸ on a job in Next up, or drag it here.", 12);
        b->setAlignment(Qt::AlignCenter);
        ev->addWidget(a);
        ev->addWidget(b);
        m_bench->addWidget(empty);
    }
    m_bench->addStretch();

    m_side->addWidget(section("Next up", "neutral", firstStage("queue"), next, "next", "Nothing waiting to start"));
    m_side->addWidget(section("Waiting", "amber", firstStage("waiting"), waiting, "waiting", "Nothing waiting on parts or clients"));
    m_side->addWidget(section("To pick up", "green", firstStage("ready"), pickup, "pickup", "No devices waiting for their owner"));
    m_side->addStretch();
}

QWidget* BoardPage::benchCard(const QJsonObject& t)
{
    const QJsonObject full = m_details.value(t.value("id").toString(), t);
    auto* card = new Draggable(t, false, [this, t](const QString& stage) { move(t, stage); });
    card->setProperty("uiCard", true);
    card->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* v = new QVBoxLayout(card);
    v->setContentsMargins(18, 16, 18, 16);
    v->setSpacing(12);

    // Device, client, ready-by.
    auto* top = W::row(12);
    top->addWidget(W::deviceTile(t.value("category").toString(), W::px(46), App::get().stageTone(t.value("status").toString())), 0, Qt::AlignTop);
    auto* names = W::column(2);
    names->addWidget(elided(modelOf(t), 17, 800, W::textColor()));
    QStringList sub{t.value("number").toString(), t.value("client_name").toString()};
    if (!t.value("client_phone").toString().isEmpty()) sub << Fmt::phone(t.value("client_phone").toString());
    names->addWidget(elided(sub.join("  ·  "), 12, 400, W::mutedColor()));
    top->addLayout(names, 1);
    auto* right = W::column(4);
    auto* pillRow = W::row(6);
    pillRow->addStretch();
    if (stagesOfKind("active").size() > 1)
        pillRow->addWidget(new Pill(App::get().stageName(t.value("status").toString()), App::get().stageTone(t.value("status").toString()), true, 11));
    pillRow->addWidget(duePill(t));
    right->addLayout(pillRow);
    const QString since = stageSince(full);
    if (!since.isEmpty()) {
        const qint64 days = spanDays(since);
        auto* age = W::text("on the bench for " + span(since), 11, 400, days >= 3 ? Tones::fg("red") : days >= 2 ? Tones::fg("amber") : W::mutedColor());
        age->setAlignment(Qt::AlignRight);
        right->addWidget(age);
    }
    top->addLayout(right);
    v->addLayout(top);

    // What the client said | planned repairs.
    auto* mid = W::row(24);
    auto* said = W::column(4);
    said->addWidget(W::text("CLIENT SAYS", 10, 800, W::mutedColor()));
    auto* problem = W::text(t.value("problem").toString().isEmpty() ? QString("—") : t.value("problem").toString(), 13, 500);
    problem->setWordWrap(true);
    said->addWidget(problem);
    mid->addLayout(said, 1);

    auto* plan = W::column(6);
    const QJsonArray lines = full.value("lines").toArray();
    int done = 0;
    for (const QJsonValue& lv : lines) done += lv.toObject().value("done").toBool();
    plan->addWidget(W::text(lines.isEmpty() ? QString("PLANNED REPAIRS") : QString("PLANNED REPAIRS  ·  %1/%2").arg(done).arg(lines.size()),
                            10, 800, W::mutedColor()));
    if (lines.isEmpty()) plan->addWidget(W::muted("No repairs added yet. Open the ticket to add them.", 12));
    for (const QJsonValue& lv : lines) {
        const QJsonObject l = lv.toObject();
        const bool isDone = l.value("done").toBool();
        auto* row = W::row(9);
        auto* box = new QPushButton;
        box->setCursor(Qt::PointingHandCursor);
        box->setToolTip(isDone ? "Mark as not done" : "Mark as done");
        box->setFixedSize(20, 20);
        if (isDone) {
            box->setIcon(LineIcons::icon("check", Qt::white, 13));
            box->setStyleSheet(QString("QPushButton{background-color:%1;border:none;border-radius:6px;padding:0;min-height:0;min-width:0;}")
                                   .arg(Tones::fg("green").name()));
        } else {
            box->setStyleSheet(QString("QPushButton{background:transparent;border:1.5px solid %1;border-radius:6px;padding:0;min-height:0;min-width:0;}"
                                       "QPushButton:hover{border-color:%2;}").arg(W::mutedColor().name(), Tones::fg("green").name()));
        }
        connect(box, &QPushButton::clicked, this, [this, l, isDone]() {
            App::get().api()->put("/api/v2/lines/" + l.value("id").toString(), QJsonObject{{"done", !isDone}}, this, [this](const Reply& r) {
                if (!r.ok()) { Toast::error(this, r.error()); return; }
                reload();
            });
        });
        row->addWidget(box);
        row->addWidget(elided(l.value("description").toString(), 13, 500, isDone ? W::mutedColor() : W::textColor()), 1);
        row->addWidget(W::text(Fmt::money(l.value("price").toDouble()), 12, 600, W::mutedColor()));
        plan->addLayout(row);
    }
    mid->addLayout(plan, 1);
    mid->setAlignment(said, Qt::AlignTop);
    mid->setAlignment(plan, Qt::AlignTop);
    v->addLayout(mid);

    // The newest note.
    const QJsonObject note = lastNote(full);
    if (!note.isEmpty()) {
        auto* box = new QFrame;
        box->setObjectName("benchNote");
        box->setStyleSheet(QString("QFrame#benchNote{background-color:%1;border:none;border-left:3px solid %2;border-radius:10px;}")
                               .arg(Tones::bg("amber").name(), Tones::fg("amber").name()));
        auto* nv = new QVBoxLayout(box);
        nv->setContentsMargins(14, 10, 14, 11);
        nv->setSpacing(4);
        auto* nh = W::row(7);
        nh->addWidget(W::icon("note", Tones::fg("amber"), 15));
        nh->addWidget(W::text("Last note  ·  " + Fmt::when(note.value("at").toString()), 11, 700, Tones::fg("amber")), 1);
        nv->addLayout(nh);
        auto* text = W::text(note.value("text").toString(), 13);
        text->setWordWrap(true);
        nv->addWidget(text);
        v->addWidget(box);
    }

    v->addWidget(W::hline());

    // Actions.
    auto* actions = W::row(8);
    QPushButton* addNote = W::quiet("Add note", "edit");
    connect(addNote, &QPushButton::clicked, this, [this, t]() {
        Dialogs::addNote(this, t, [this]() { reload(); });
    });
    actions->addWidget(addNote);
    actions->addStretch();
    if (!stagesOfKind("waiting").isEmpty()) {
        QPushButton* wait = W::quiet("Waiting…", "clock");
        connect(wait, &QPushButton::clicked, this, [this, t, wait]() {
            QMenu menu(this);
            for (const QString& key : stagesOfKind("waiting"))
                menu.addAction(LineIcons::icon("clock", Tones::fg(App::get().stageTone(key)), 16), App::get().stageName(key),
                               [this, t, key]() { move(t, key); });
            const QString queue = firstStage("queue");
            if (!queue.isEmpty()) {
                menu.addSeparator();
                menu.addAction(LineIcons::icon("undo", W::textColor(), 16), "Back to " + App::get().stageName(queue),
                               [this, t, queue]() { move(t, queue); });
            }
            menu.exec(wait->mapToGlobal(QPoint(0, wait->height() + 4)));
        });
        actions->addWidget(wait);
    }
    if (!firstStage("cancelled").isEmpty()) {
        QPushButton* failed = W::button("Unrepairable", "outlineDanger");
        failed->setIcon(LineIcons::icon("x", Tones::fg("red"), 16));
        failed->setIconSize(QSize(16, 16));
        connect(failed, &QPushButton::clicked, this, [this, t]() { move(t, firstStage("cancelled")); });
        actions->addWidget(failed);
    }
    if (!firstStage("ready").isEmpty()) {
        QPushButton* repaired = W::button("Repaired", "add", "check");
        connect(repaired, &QPushButton::clicked, this, [this, t]() { move(t, firstStage("ready")); });
        actions->addWidget(repaired);
    }
    v->addLayout(actions);
    return card;
}

QWidget* BoardPage::sideRow(const QJsonObject& t, const QString& section)
{
    const QString status = t.value("status").toString();
    const QString tone = App::get().stageTone(status);
    auto* row = new Draggable(t, true, [this, t](const QString& stage) { move(t, stage); });
    row->setObjectName("boardRow");
    const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
    row->setStyleSheet(QString("QFrame#boardRow{background-color:%1;border:none;border-radius:10px;}")
                           .arg(light ? "#FDFBF8" : "rgba(255,255,255,0.06)"));
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(10, 9, 9, 9);
    h->setSpacing(10);
    h->addWidget(W::deviceTile(t.value("category").toString(), W::px(32), tone));
    auto* names = W::column(1);
    names->addWidget(elided(modelOf(t), 13, 700, W::textColor()));
    names->addWidget(elided(t.value("number").toString() + "  ·  " + t.value("client_name").toString(), 11, 400, W::mutedColor()));
    h->addLayout(names, 1);

    QPushButton* action = nullptr;
    auto small = [](const QString& icon, const QString& tip, const QString& tone) {
        auto* b = new QPushButton;
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(tip);
        b->setIcon(LineIcons::icon(icon, Tones::fg(tone), 16));
        b->setIconSize(QSize(16, 16));
        const int s = W::px(30);
        b->setFixedSize(s, s);
        QColor hover = Tones::fg(tone);
        hover.setAlphaF(0.30);
        b->setStyleSheet(QString("QPushButton{background-color:%1;border:none;border-radius:%2px;padding:0;"
                                 "min-width:%3px;max-width:%3px;min-height:%3px;max-height:%3px;}"
                                 "QPushButton:hover{background-color:%4;}")
                             .arg(Tones::bg(tone).name()).arg(s / 2).arg(s).arg(hover.name(QColor::HexArgb)));
        return b;
    };
    if (section == "next") {
        h->addWidget(duePill(t, 10));
        const QString bench = firstStage("active");
        if (!bench.isEmpty()) {
            action = small("chevr", "Start: put it on the bench", "blue");
            connect(action, &QPushButton::clicked, this, [this, t, bench]() { move(t, bench); });
        }
    } else if (section == "waiting") {
        QString name = App::get().stageName(status);
        if (name.startsWith("Waiting for ", Qt::CaseInsensitive)) name = name.mid(12);
        const QJsonObject full = m_details.value(t.value("id").toString());
        const QString since = full.isEmpty() ? QString() : stageSince(full);
        h->addWidget(new Pill(since.isEmpty() ? name : name + " · " + span(since), tone, false, 10));
        const QString bench = firstStage("active");
        if (!bench.isEmpty()) {
            action = small("undo", "Back on the bench", "blue");
            connect(action, &QPushButton::clicked, this, [this, t, bench]() { move(t, bench); });
        }
    } else {
        // Has the client been called? That matters most here.
        const QString again = t.value("call_again_at").toString();
        if (t.value("contacted_at").toString().isEmpty())
            h->addWidget(new Pill("Call", "amber", false, 10));
        else if (!again.isEmpty() && Fmt::local(again) <= QDateTime::currentDateTime())
            h->addWidget(new Pill("Call again", "red", false, 10));
        else if (t.value("contact_status").toString() == "will_come" && !t.value("pickup_at").toString().isEmpty())
            h->addWidget(new Pill("Comes " + Fmt::when(t.value("pickup_at").toString()).toLower(), "blue", false, 10));
        else
            h->addWidget(new Pill(App::get().stageName(status), tone, false, 10));
        action = small("check", "Picked up: hand it back and archive", "green");
        connect(action, &QPushButton::clicked, this, [this, t]() {
            Dialogs::pickup(this, t, [this, t](const QJsonObject&) {
                Toast::show(this, t.value("number").toString() + " picked up", "Moved to the archive.");
                reload();
            });
        });
    }
    if (action) h->addWidget(action);
    return row;
}

QFrame* BoardPage::section(const QString& title, const QString& tone, const QString& dropStage, const QList<QJsonObject>& rows,
                           const QString& key, const QString& empty)
{
    auto* box = new DropZone(dropStage, [this](const QString& id, const QString& stage) { moveById(id, stage); });
    box->setProperty("uiCard", true);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(10, 12, 10, 10);
    v->setSpacing(6);
    auto* h = W::row(8);
    auto* dot = new QLabel;
    dot->setFixedSize(8, 8);
    dot->setStyleSheet(QString("background-color:%1;border-radius:4px;").arg(Tones::fg(tone).name()));
    h->addSpacing(4);
    h->addWidget(dot);
    h->addWidget(W::text(title, 13, 800));
    h->addWidget(W::text(QString::number(rows.size()), 12, 700, W::mutedColor()));
    h->addStretch();
    if (key == "next" && !rows.isEmpty() && !firstStage("active").isEmpty()) {
        auto* start = new QPushButton("Start next");
        start->setCursor(Qt::PointingHandCursor);
        start->setToolTip("Put the oldest job on the bench");
        start->setStyleSheet(QString("QPushButton{background:transparent;border:none;color:%1;font-weight:600;font-size:%2px;padding:0 4px;min-height:0;}"
                                     "QPushButton:hover{text-decoration:underline;}").arg(W::accentColor().name()).arg(W::px(12)));
        const QJsonObject first = rows.first();
        connect(start, &QPushButton::clicked, this, [this, first]() { move(first, firstStage("active")); });
        h->addWidget(start);
    }
    v->addLayout(h);
    v->addSpacing(2);
    for (const QJsonObject& t : rows) v->addWidget(sideRow(t, key));
    if (rows.isEmpty()) {
        auto* e = W::muted(empty, 12);
        e->setContentsMargins(6, 4, 6, 6);
        v->addWidget(e);
    }
    return box;
}

void BoardPage::move(const QJsonObject& t, const QString& stage)
{
    if (stage.isEmpty() || t.value("status").toString() == stage) return;
    Dialogs::moveStage(this, t, stage, [this](const QJsonObject& u) {
        Toast::show(this, QString("%1 moved to %2").arg(u.value("number").toString(), App::get().stageName(u.value("status").toString())),
                    "Saved in its repair history.");
        reload();
    });
}

void BoardPage::moveById(const QString& id, const QString& stage)
{
    const QJsonObject t = summary(id);
    if (t.isEmpty()) return;
    // Dropping a waiting or finished job on a list of the same kind changes nothing.
    auto group = [](const QString& kind) { return kind == "cancelled" ? QString("ready") : kind; };
    if (group(App::get().stageKind(t.value("status").toString())) == group(App::get().stageKind(stage))) return;
    move(t, stage);
}
