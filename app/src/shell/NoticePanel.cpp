#include "NoticePanel.h"

#include "App.h"
#include "LineIcons.h"
#include "Notices.h"
#include "Page.h"
#include "StyleManager.h"
#include "Widgets.h"

#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>

namespace {

// One notification: tone icon, title and details, time, dismiss.
QWidget* row(const QJsonObject& n, NoticePanel* panel)
{
    auto* r = new Clickable;
    r->setObjectName("noticeRow");
    const bool unread = !n.value("read").toBool();
    auto* h = new QHBoxLayout(r);
    h->setContentsMargins(10, 9, 6, 9);
    h->setSpacing(10);
    const QString tone = Notices::tone(n);
    auto* dot = new QLabel;
    dot->setFixedSize(W::px(32), W::px(32));
    dot->setAlignment(Qt::AlignCenter);
    dot->setPixmap(LineIcons::pixmap(Notices::icon(n), Tones::fg(tone), 16));
    dot->setStyleSheet(QString("background-color:%1;border-radius:%2px;").arg(Tones::bg(tone).name()).arg(W::px(32) / 2));
    h->addWidget(dot, 0, Qt::AlignTop);
    auto* texts = W::column(2);
    auto* top = W::row(6);
    auto* title = W::text(Notices::title(n), 13, unread ? 800 : 600);
    title->setWordWrap(true);
    top->addWidget(title, 1);
    top->addWidget(W::muted(Fmt::ago(n.value("at").toString()), 11), 0, Qt::AlignTop);
    texts->addLayout(top);
    auto* sub = W::muted(Notices::subtitle(n), 12);
    sub->setWordWrap(true);
    texts->addWidget(sub);
    h->addLayout(texts, 1);
    auto* close = new QPushButton;
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip("Dismiss");
    close->setIcon(LineIcons::icon("x", W::mutedColor(), 14));
    close->setFixedSize(24, 24);
    close->setStyleSheet("QPushButton{background:transparent;border:none;border-radius:12px;padding:0;min-height:0;min-width:0;}"
                         "QPushButton:hover{background-color:rgba(128,128,128,0.18);}");
    h->addWidget(close, 0, Qt::AlignTop);
    if (unread) {
        auto* u = new QLabel;
        u->setFixedSize(8, 8);
        u->setStyleSheet(QString("background-color:%1;border-radius:4px;").arg(W::accentColor().name()));
        h->insertWidget(0, u, 0, Qt::AlignVCenter);
    }
    const QString key = n.value("key").toString();
    const QString ticket = n.value("ticket_id").toString();
    QObject::connect(close, &QPushButton::clicked, panel, [key]() { Notices::get().dismiss(key); });
    QObject::connect(r, &Clickable::clicked, panel, [panel, ticket]() {
        panel->hide();
        if (!ticket.isEmpty()) Nav::openTicket(ticket);
    });
    return r;
}

} // namespace

NoticePanel::NoticePanel(QWidget* parent) : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedWidth(W::px(420));
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(18, 16, 18, 18);
    v->setSpacing(8);
    auto* head = W::row(8);
    head->addWidget(W::text("Notifications", 16, 800), 1);
    v->addLayout(head);
    m_listHost = new QWidget;
    m_list = new QVBoxLayout(m_listHost);
    m_list->setContentsMargins(0, 0, 4, 0);
    m_list->setSpacing(2);
    QScrollArea* scroll = W::scroll(m_listHost);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    v->addWidget(scroll, 1);
    connect(&Notices::get(), &Notices::updated, this, [this]() { if (isVisible()) rebuild(); });
}

void NoticePanel::rebuild()
{
    while (QLayoutItem* item = m_list->takeAt(0)) {
        if (item->widget()) W::discard(item->widget());
        delete item;
    }
    const QJsonArray items = Notices::get().items();
    if (items.isEmpty()) {
        auto* e = W::column(6);
        auto* icon = W::icon("check", Tones::fg("green"), 28);
        icon->setAlignment(Qt::AlignCenter);
        e->addSpacing(24);
        e->addWidget(icon);
        auto* a = W::text("All caught up", 14, 700);
        a->setAlignment(Qt::AlignCenter);
        e->addWidget(a);
        auto* b = W::muted("Nothing late, no client to call.", 12);
        b->setAlignment(Qt::AlignCenter);
        e->addWidget(b);
        e->addSpacing(24);
        m_list->addLayout(e);
    }
    for (const QJsonValue& v : items) m_list->addWidget(row(v.toObject(), this));
    m_list->addStretch();
    const int rows = qMin<int>(items.size(), 6);
    setFixedHeight(items.isEmpty() ? W::px(240) : qMin(W::px(560), W::px(70) + rows * W::px(74)));
}

void NoticePanel::popup(const QPoint& at)
{
    rebuild();
    QPoint p = at;
    if (QScreen* s = screen()) {
        const QRect area = s->availableGeometry();
        p.setX(qBound(area.left() + 8, p.x(), area.right() - width() - 8));
        p.setY(qBound(area.top() + 8, p.y(), area.bottom() - height() - 8));
    }
    move(p);
    show();
    Notices::get().markAllRead();
}

void NoticePanel::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(6, 4, -6, -8);
    for (int i = 6; i >= 1; --i) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 12));
        p.drawRoundedRect(box.adjusted(-i + 2, -i + 4, i - 2, i), 18, 18);
    }
    const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
    p.setBrush(light ? QColor("#FDFAF1") : QColor("#232B3B"));
    p.setPen(QPen(W::lineColor(), 1));
    p.drawRoundedRect(box, 16, 16);
}
