#include "Widgets.h"

#include "App.h"
#include "LineIcons.h"
#include "LocalSettings.h"
#include "StyleManager.h"
#include "TableDelegates.h"

#include <QApplication>
#include <QButtonGroup>
#include <QGraphicsOpacityEffect>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QPointer>
#include <QPropertyAnimation>
#include <QTimer>

namespace W {

int px(int size)
{
    const QString f = LocalSettings::load().fontSize;
    const double scale = f == "large" ? 1.3 : f == "medium" ? 1.15 : 1.0;
    return qRound(size * scale);
}

QColor textColor() { return LineIcons::colors().text; }
QColor mutedColor() { return LineIcons::colors().muted; }
QColor accentColor() { return LineIcons::colors().accent; }

QColor lineColor()
{
    return StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light ? QColor(120, 90, 50, 51)
                                                                               : QColor(255, 255, 255, 28);
}

void discard(QWidget* w)
{
    if (!w) return;
    w->hide();
    if (QWidget* p = w->parentWidget())
        if (p->layout()) p->layout()->removeWidget(w);
    w->deleteLater();
}

QColor selectionColor()
{
    QColor c = accentColor();
    c.setAlpha(51);
    return c;
}

QLabel* text(const QString& t, int size, int weight, const QColor& color)
{
    auto* l = new QLabel(t);
    const QColor c = color.isValid() ? color : textColor();
    l->setStyleSheet(QString("QLabel{font-size:%1px;font-weight:%2;color:%3;background:transparent;border:none;padding:0;}")
                         .arg(px(size)).arg(weight).arg(c.name(QColor::HexArgb)));
    return l;
}

QLabel* muted(const QString& t, int size) { return text(t, size, 400, mutedColor()); }

QLabel* role(const QString& t, const char* uiRole)
{
    auto* l = new QLabel(t);
    l->setProperty("uiRole", uiRole);
    return l;
}

QLabel* icon(const QString& name, const QColor& color, int size)
{
    auto* l = new QLabel;
    l->setPixmap(LineIcons::pixmap(name, color, size));
    l->setFixedSize(size, size);
    l->setStyleSheet("background:transparent;border:none;");
    return l;
}

void setDeviceTile(QLabel* l, const QString& category, int size, const QString& tone)
{
    const QColor fg = tone == "neutral" ? textColor() : Tones::fg(tone);
    QColor bg = tone == "neutral" ? (StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light
                                         ? QColor(120, 90, 50, 26) : QColor(255, 255, 255, 18))
                                  : Tones::bg(tone);
    l->setFixedSize(size, size);
    l->setAlignment(Qt::AlignCenter);
    l->setPixmap(LineIcons::pixmap(App::get().categoryIcon(category), fg, size * 6 / 10));
    l->setStyleSheet(QString("QLabel{background-color:rgba(%1,%2,%3,%4);border-radius:%5px;border:none;}")
                         .arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(bg.alpha()).arg(size * 3 / 10));
    l->setToolTip(App::get().categoryName(category));
}

QLabel* deviceTile(const QString& category, int size, const QString& tone)
{
    auto* l = new QLabel;
    setDeviceTile(l, category, size, tone);
    return l;
}

QLabel* avatar(const QString& name, int size)
{
    auto* l = new QLabel;
    l->setPixmap(avatarPixmap(name, size));
    l->setFixedSize(size, size);
    l->setStyleSheet("background:transparent;border:none;");
    return l;
}

QFrame* card(int margin, int spacing)
{
    auto* f = new QFrame;
    f->setProperty("uiCard", true);
    auto* v = new QVBoxLayout(f);
    v->setContentsMargins(margin, margin, margin, margin);
    v->setSpacing(spacing);
    return f;
}

QVBoxLayout* cardLayout(QFrame* card) { return static_cast<QVBoxLayout*>(card->layout()); }

QFrame* hline()
{
    auto* f = new QFrame;
    f->setProperty("uiSep", true);
    return f;
}

QPushButton* button(const QString& t, const char* style, const QString& iconName)
{
    auto* b = new QPushButton(t);
    b->setCursor(Qt::PointingHandCursor);
    if (style) b->setProperty("btnStyle", style);
    if (!iconName.isEmpty()) {
        b->setIcon(LineIcons::icon(iconName, style ? QColor(Qt::white) : textColor(), 16));
        b->setIconSize(QSize(16, 16));
    }
    return b;
}

QPushButton* quiet(const QString& t, const QString& iconName)
{
    auto* b = new QPushButton(t);
    b->setObjectName("modalQuiet");
    b->setCursor(Qt::PointingHandCursor);
    if (!iconName.isEmpty()) {
        b->setIcon(LineIcons::icon(iconName, textColor(), 16));
        b->setIconSize(QSize(16, 16));
    }
    return b;
}

QPushButton* round(const QString& iconName, const QColor& background, const QString& tip)
{
    auto* b = new QPushButton;
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(tip);
    b->setIcon(LineIcons::icon(iconName, background.isValid() ? QColor(Qt::white) : textColor(), 18));
    b->setIconSize(QSize(18, 18));
    const QString bg = background.isValid() ? QString("background-color:%1;border:1px solid %1;").arg(background.name()) : QString();
    b->setStyleSheet(QString("QPushButton{%1border-radius:19px;padding:0;min-width:38px;max-width:38px;min-height:38px;max-height:38px;}").arg(bg));
    return b;
}

QLineEdit* search(const QString& placeholder)
{
    auto* e = new QLineEdit;
    e->setPlaceholderText(placeholder);
    e->setClearButtonEnabled(true);
    e->addAction(LineIcons::icon("search", mutedColor(), 16), QLineEdit::LeadingPosition);
    return e;
}

QLabel* kpi(const QString& t, const char* objectName)
{
    auto* l = new QLabel(t);
    l->setObjectName(objectName);
    return l;
}

QScrollArea* scroll(QWidget* content, bool horizontal)
{
    auto* s = new QScrollArea;
    s->setProperty("uiScroll", true);
    s->setWidgetResizable(true);
    s->setFrameShape(QFrame::NoFrame);
    s->setHorizontalScrollBarPolicy(horizontal ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    content->setAttribute(Qt::WA_TranslucentBackground);
    s->setWidget(content);
    s->viewport()->setAutoFillBackground(false);
    return s;
}

QHBoxLayout* row(int spacing)
{
    auto* h = new QHBoxLayout;
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(spacing);
    return h;
}

QVBoxLayout* column(int spacing)
{
    auto* v = new QVBoxLayout;
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(spacing);
    return v;
}

QWidget* factRow(const QString& label, QLabel** value)
{
    auto* w = new QWidget;
    w->setAttribute(Qt::WA_TranslucentBackground);
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 1, 0, 1);
    h->setSpacing(8);
    h->addWidget(muted(label, 12));
    h->addStretch();
    *value = text(QString(), 13, 600);
    (*value)->setTextInteractionFlags(Qt::TextSelectableByMouse);
    h->addWidget(*value);
    return w;
}

} // namespace W

// ---------------------------------------------------------------------------

Clickable::Clickable(QWidget* parent) : QFrame(parent)
{
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_Hover);
}

void Clickable::mouseReleaseEvent(QMouseEvent* e)
{
    QFrame::mouseReleaseEvent(e);
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        emit clicked();
}

void Clickable::enterEvent(QEnterEvent* e)
{
    QFrame::enterEvent(e);
    m_hover = true;
    update();
}

void Clickable::leaveEvent(QEvent* e)
{
    QFrame::leaveEvent(e);
    m_hover = false;
    update();
}

void Clickable::paintEvent(QPaintEvent* e)
{
    if (m_hover) {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
        p.setBrush(light ? QColor(120, 90, 50, 22) : QColor(255, 255, 255, 18));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
    }
    QFrame::paintEvent(e);
}

// ---------------------------------------------------------------------------

QSize pillSize(const QString& text, int size, bool dot)
{
    QFont f = QApplication::font();
    f.setPixelSize(W::px(size));
    f.setBold(true);
    return {QFontMetrics(f).horizontalAdvance(text) + (dot ? 32 : 20), W::px(size) + 12};
}

void paintPill(QPainter* p, const QRectF& r, const QString& text, const QString& tone, bool dot, int size)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    QColor edge = Tones::fg(tone);
    edge.setAlpha(70);
    p->setPen(QPen(edge, 1));
    p->setBrush(Tones::bg(tone));
    const QRectF rr = r.adjusted(0.5, 0.5, -0.5, -0.5);
    p->drawRoundedRect(rr, rr.height() / 2, rr.height() / 2);
    QFont f = QApplication::font();
    f.setPixelSize(W::px(size));
    f.setBold(true);
    p->setFont(f);
    p->setPen(Tones::fg(tone));
    if (dot) {
        p->setPen(Qt::NoPen);
        p->setBrush(Tones::fg(tone));
        p->drawEllipse(QPointF(r.left() + 11, r.center().y()), 3.5, 3.5);
        p->setPen(Tones::fg(tone));
        p->drawText(r.adjusted(19, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
    } else {
        p->drawText(r, Qt::AlignCenter, text);
    }
    p->restore();
}

Pill::Pill(const QString& text, const QString& tone, bool dot, int size, QWidget* parent)
    : QWidget(parent), m_text(text), m_tone(tone), m_dot(dot), m_size(size)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TranslucentBackground);
}

void Pill::set(const QString& text, const QString& tone)
{
    m_text = text;
    m_tone = tone;
    updateGeometry();
    update();
}

QSize Pill::sizeHint() const { return pillSize(m_text, m_size, m_dot); }

void Pill::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    paintPill(&p, QRectF(rect()), m_text, m_tone, m_dot, m_size);
}

// ---------------------------------------------------------------------------

Stepper::Stepper(QWidget* parent) : QWidget(parent)
{
    setMinimumHeight(W::px(56));
    setAttribute(Qt::WA_TranslucentBackground);
}

void Stepper::set(const QStringList& steps, int current, bool cancelled)
{
    m_steps = steps;
    m_current = current;
    m_cancelled = cancelled;
    update();
}

void Stepper::paintEvent(QPaintEvent*)
{
    if (m_steps.isEmpty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int n = m_steps.size();
    const qreal slot = width() / qreal(n);
    const qreal y = 15;
    const QColor done = Tones::fg("green");
    const QColor now = m_cancelled ? Tones::fg("red") : W::accentColor();
    for (int i = 0; i < n - 1; ++i) {
        p.setPen(QPen(i < m_current ? done : W::lineColor(), 2));
        p.drawLine(QPointF(slot * (i + .5) + 13, y), QPointF(slot * (i + 1.5) - 13, y));
    }
    QFont f = font();
    for (int i = 0; i < n; ++i) {
        const QPointF c(slot * (i + .5), y);
        if (i < m_current) {
            p.setPen(Qt::NoPen);
            p.setBrush(done);
            p.drawEllipse(c, 10, 10);
            p.drawPixmap(QRectF(c.x() - 7, c.y() - 7, 14, 14), LineIcons::pixmap("check", Qt::white, 14), QRectF(0, 0, 42, 42));
        } else if (i == m_current) {
            QColor halo = now;
            halo.setAlpha(60);
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(c, 13, 13);
            p.setBrush(now);
            p.drawEllipse(c, 8.5, 8.5);
        } else {
            p.setPen(QPen(W::lineColor(), 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(c, 8, 8);
        }
        f.setPixelSize(W::px(12));
        f.setBold(i == m_current);
        p.setFont(f);
        p.setPen(i == m_current ? W::textColor() : W::mutedColor());
        p.drawText(QRectF(slot * i, y + 16, slot, W::px(22)), Qt::AlignCenter, m_steps[i]);
    }
}

// ---------------------------------------------------------------------------

FlowLayout::FlowLayout(QWidget* parent, int spacing) : QLayout(parent), m_spacing(spacing)
{
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout()
{
    while (QLayoutItem* item = takeAt(0))
        delete item;
}

void FlowLayout::addItem(QLayoutItem* item) { m_items.append(item); }

QLayoutItem* FlowLayout::takeAt(int i) { return (i >= 0 && i < m_items.size()) ? m_items.takeAt(i) : nullptr; }

QSize FlowLayout::minimumSize() const
{
    QSize s;
    for (QLayoutItem* item : m_items)
        s = s.expandedTo(item->minimumSize());
    return s;
}

void FlowLayout::setGeometry(const QRect& rect)
{
    QLayout::setGeometry(rect);
    doLayout(rect, false);
}

int FlowLayout::doLayout(const QRect& rect, bool testOnly) const
{
    int x = rect.x(), y = rect.y(), lineHeight = 0;
    for (QLayoutItem* item : m_items) {
        if (item->widget() && item->widget()->isHidden()) continue;
        const QSize hint = item->sizeHint();
        int nextX = x + hint.width() + m_spacing;
        if (nextX - m_spacing > rect.right() + 1 && lineHeight > 0) {
            x = rect.x();
            y += lineHeight + m_spacing;
            nextX = x + hint.width() + m_spacing;
            lineHeight = 0;
        }
        if (!testOnly)
            item->setGeometry(QRect(QPoint(x, y), hint));
        x = nextX;
        lineHeight = qMax(lineHeight, hint.height());
    }
    return y + lineHeight - rect.y();
}

// ---------------------------------------------------------------------------

Chips::Chips(bool multiple, QWidget* parent) : QWidget(parent), m_multiple(multiple)
{
    setAttribute(Qt::WA_TranslucentBackground);
    m_flow = new FlowLayout(this, 6);
}

QPushButton* Chips::add(const QString& value, const QString& label, const QPixmap& icon)
{
    auto* b = new QPushButton(label, this);
    b->setObjectName("discountChip");
    b->setCheckable(true);
    b->setCursor(Qt::PointingHandCursor);
    b->setProperty("chipValue", value);
    if (!icon.isNull()) {
        b->setIcon(QIcon(icon));
        b->setIconSize(QSize(16, 16));
    }
    connect(b, &QPushButton::clicked, this, [this, b](bool checked) {
        if (!m_multiple) {
            for (QPushButton* o : std::as_const(m_buttons))
                o->setChecked(o == b);
            if (!checked) b->setChecked(true);
        }
        emit changed();
    });
    m_buttons.append(b);
    m_flow->addWidget(b);
    return b;
}

void Chips::clear()
{
    for (QPushButton* b : std::as_const(m_buttons)) {
        b->hide();
        m_flow->removeWidget(b);
        b->deleteLater();
    }
    m_buttons.clear();
}

QStringList Chips::selected() const
{
    QStringList out;
    for (QPushButton* b : m_buttons)
        if (b->isChecked()) out << b->property("chipValue").toString();
    return out;
}

QString Chips::current() const { return selected().value(0); }

void Chips::setSelected(const QStringList& values)
{
    for (QPushButton* b : std::as_const(m_buttons))
        b->setChecked(values.contains(b->property("chipValue").toString()));
}

void Chips::setCurrent(const QString& value) { setSelected({value}); }

// ---------------------------------------------------------------------------

Segment::Segment(const QStringList& items, QWidget* parent) : QWidget(parent)
{
    setObjectName("ticketsSeg");
    setAttribute(Qt::WA_StyledBackground, true);
    auto* h = new QHBoxLayout(this);
    h->setContentsMargins(3, 3, 3, 3);
    h->setSpacing(2);
    for (int i = 0; i < items.size(); ++i) {
        auto* b = new QPushButton(items[i]);
        b->setObjectName("ticketsSegItem");
        b->setCheckable(true);
        b->setChecked(i == 0);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, i]() {
            setCurrent(i);
            emit changed(i);
        });
        m_buttons.append(b);
        h->addWidget(b);
    }
}

void Segment::setCurrent(int i)
{
    m_current = i;
    for (int k = 0; k < m_buttons.size(); ++k)
        m_buttons[k]->setChecked(k == i);
}

void Segment::setItemVisible(int i, bool visible)
{
    if (i >= 0 && i < m_buttons.size())
        m_buttons[i]->setVisible(visible);
}

// ---------------------------------------------------------------------------

namespace {

class ToastWidget : public QWidget {
public:
    ToastWidget(QWidget* window, const QString& title, const QString& sub, const QString& tone, const QString& icon,
                std::function<void()> onClick = nullptr)
        : QWidget(window), m_title(title), m_sub(sub), m_tone(tone), m_icon(icon), m_click(std::move(onClick))
    {
        if (m_click) setCursor(Qt::PointingHandCursor);
        else setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_TranslucentBackground);
        QFont f = font();
        f.setPixelSize(W::px(13));
        f.setBold(true);
        QFont f2 = f;
        f2.setBold(false);
        f2.setPixelSize(W::px(12));
        const int w = qMin(window->width() - 48, qMax(QFontMetrics(f).horizontalAdvance(title),
                                                      QFontMetrics(f2).horizontalAdvance(sub)) + 74);
        resize(w, sub.isEmpty() ? W::px(46) + 8 : W::px(58) + 8);
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(6, 4, -6, -6);
        for (int i = 6; i >= 1; --i) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 10));
            p.drawRoundedRect(box.adjusted(-i + 2, -i + 4, i - 2, i), 16, 16);
        }
        const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
        p.setBrush(light ? QColor("#FDFAF1") : QColor("#2A3446"));
        p.setPen(QPen(W::lineColor(), 1));
        p.drawRoundedRect(box, 14, 14);
        p.setPen(Qt::NoPen);
        p.setBrush(Tones::fg(m_tone));
        const QPointF c(box.left() + 24, box.center().y());
        p.drawEllipse(c, 12, 12);
        p.drawPixmap(QRectF(c.x() - 8, c.y() - 8, 16, 16), LineIcons::pixmap(m_icon, Qt::white, 16), QRectF(0, 0, 48, 48));
        QFont f = font();
        f.setPixelSize(W::px(13));
        f.setBold(true);
        p.setFont(f);
        p.setPen(W::textColor());
        const QRectF textRect = box.adjusted(46, 0, -12, 0);
        if (m_sub.isEmpty()) {
            p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(m_title, Qt::ElideRight, int(textRect.width())));
            return;
        }
        p.drawText(textRect.adjusted(0, 0, 0, -textRect.height() / 2 + 2), Qt::AlignBottom | Qt::AlignLeft,
                   QFontMetrics(f).elidedText(m_title, Qt::ElideRight, int(textRect.width())));
        f.setBold(false);
        f.setPixelSize(W::px(12));
        p.setFont(f);
        p.setPen(W::mutedColor());
        p.drawText(textRect.adjusted(0, textRect.height() / 2 + 2, 0, 0), Qt::AlignTop | Qt::AlignLeft,
                   QFontMetrics(f).elidedText(m_sub, Qt::ElideRight, int(textRect.width())));
    }
    void mouseReleaseEvent(QMouseEvent*) override
    {
        if (!m_click) return;
        auto click = m_click;
        m_click = nullptr;
        hide();
        click();
    }
private:
    QString m_title, m_sub, m_tone, m_icon;
    std::function<void()> m_click;
};

QList<QPointer<ToastWidget>>& toasts()
{
    static QList<QPointer<ToastWidget>> list;
    return list;
}

void restack(QWidget* window)
{
    int y = window->height() - 18;
    for (int i = toasts().size() - 1; i >= 0; --i) {
        ToastWidget* t = toasts()[i];
        if (!t || t->parentWidget() != window) continue;
        y -= t->height();
        t->move(window->width() - t->width() - 18, y);
        y -= 6;
    }
}

} // namespace

void Toast::show(QWidget* window, const QString& title, const QString& subtitle, const QString& tone, const QString& icon)
{
    action(window, title, subtitle, tone, icon, nullptr);
}

void Toast::action(QWidget* window, const QString& title, const QString& subtitle, const QString& tone, const QString& icon,
                   std::function<void()> onClick)
{
    if (!window) return;
    window = window->window();
    toasts().removeAll(nullptr);
    while (toasts().size() >= 4) {
        if (toasts().first()) toasts().first()->deleteLater();
        toasts().removeFirst();
    }
    auto* t = new ToastWidget(window, title, subtitle, tone, icon, std::move(onClick));
    toasts().append(t);
    restack(window);
    auto* fx = new QGraphicsOpacityEffect(t);
    t->setGraphicsEffect(fx);
    t->show();
    t->raise();
    auto* in = new QPropertyAnimation(fx, "opacity", t);
    in->setDuration(180);
    in->setStartValue(0.0);
    in->setEndValue(1.0);
    in->start(QAbstractAnimation::DeleteWhenStopped);
    QPointer<ToastWidget> guard(t);
    QTimer::singleShot(tone == "red" ? 6500 : (t->cursor().shape() == Qt::PointingHandCursor ? 6000 : 4200), t, [guard, fx, window]() {
        if (!guard) return;
        auto* out = new QPropertyAnimation(fx, "opacity", guard);
        out->setDuration(260);
        out->setStartValue(1.0);
        out->setEndValue(0.0);
        QObject::connect(out, &QPropertyAnimation::finished, guard, [guard, window]() {
            if (!guard) return;
            toasts().removeAll(guard);
            guard->deleteLater();
            restack(window);
        });
        out->start(QAbstractAnimation::DeleteWhenStopped);
    });
}

void Toast::error(QWidget* window, const QString& message)
{
    show(window, message, QString(), "red", "alert");
}

// ---------------------------------------------------------------------------

namespace {

void paintRowBackground(QPainter* p, const QStyleOptionViewItem& option, qreal flash)
{
    const QRectF r = QRectF(option.rect).adjusted(1, 1, -1, -1);
    p->setPen(Qt::NoPen);
    if (option.state & QStyle::State_Selected) {
        p->setBrush(W::selectionColor());
        p->drawRoundedRect(r, 10, 10);
        p->setBrush(W::accentColor());
        p->drawRoundedRect(QRectF(r.left(), r.top() + 10, 3, r.height() - 20), 1.5, 1.5);
    } else if (option.state & QStyle::State_MouseOver) {
        const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
        p->setBrush(light ? QColor(120, 90, 50, 18) : QColor(255, 255, 255, 15));
        p->drawRoundedRect(r, 10, 10);
    } else {
        p->setPen(QPen(W::lineColor(), 1));
        p->drawLine(QPointF(r.left() + 8, r.bottom()), QPointF(r.right() - 8, r.bottom()));
    }
    if (flash > 0) {
        QColor g = Tones::fg("green");
        g.setAlphaF(0.30 * flash);
        p->setPen(Qt::NoPen);
        p->setBrush(g);
        p->drawRoundedRect(r, 10, 10);
    }
}

void drawTile(QPainter* p, const QRect& r, const QString& category, const QString& tone)
{
    const bool light = StyleManager::loadColorScheme() == StyleManager::ColorScheme::Light;
    const QColor bg = tone == "neutral" ? (light ? QColor(120, 90, 50, 26) : QColor(255, 255, 255, 18)) : Tones::bg(tone);
    const QColor fg = tone == "neutral" ? W::textColor() : Tones::fg(tone);
    p->setPen(Qt::NoPen);
    p->setBrush(bg);
    p->drawRoundedRect(r, r.width() * 0.3, r.width() * 0.3);
    const int s = r.width() * 6 / 10;
    p->drawPixmap(QRect(r.center().x() - s / 2 + 1, r.center().y() - s / 2 + 1, s, s),
                  LineIcons::pixmap(App::get().categoryIcon(category), fg, s));
}

QFont fontPx(int size, int weight)
{
    QFont f = QApplication::font();
    f.setPixelSize(W::px(size));
    f.setWeight(QFont::Weight(weight));
    return f;
}

void drawText(QPainter* p, const QRect& r, const QString& t, const QFont& f, const QColor& c, int flags = Qt::AlignVCenter | Qt::AlignLeft)
{
    p->setFont(f);
    p->setPen(c);
    p->drawText(r, flags, QFontMetrics(f).elidedText(t, Qt::ElideRight, r.width()));
}

} // namespace

QSize TicketDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const
{
    return {400, W::px(40) + 20};
}

void TicketDelegate::paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const QJsonObject t = index.data(Qt::UserRole).toJsonObject();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    paintRowBackground(p, option, index.data(FlashRole).toDouble());
    const QRect r = option.rect.adjusted(12, 0, -12, 0);
    const int tile = W::px(36);
    drawTile(p, QRect(r.left(), r.center().y() - tile / 2, tile, tile), t.value("category").toString(), "neutral");

    // Right-hand columns shrink on narrow windows.
    const int dueW = W::px(92);
    const int statusW = W::px(146);
    const int clientW = W::px(148);
    const int x2 = r.right() - dueW - statusW - clientW - 20;
    const QRect names(r.left() + tile + 12, r.top(), qMax(80, x2 - r.left() - tile - 12), r.height());
    const QFont title = fontPx(14, 600);
    const QString model = t.value("model").toString().isEmpty() ? App::get().categoryName(t.value("category").toString())
                                                                : t.value("model").toString();
    drawText(p, QRect(names.left(), names.top() + 8, names.width(), names.height() / 2 - 6), model, title, W::textColor(),
             Qt::AlignBottom | Qt::AlignLeft);
    const QString problem = t.value("problem").toString().isEmpty() ? App::get().categoryName(t.value("category").toString())
                                                                    : t.value("problem").toString();
    drawText(p, QRect(names.left(), names.center().y() + 2, names.width(), names.height() / 2 - 8),
             t.value("number").toString() + "  ·  " + problem, fontPx(12, 400), W::mutedColor(), Qt::AlignTop | Qt::AlignLeft);

    int x = x2 + 10;
    drawText(p, QRect(x, r.top(), clientW - 8, r.height()), t.value("client_name").toString(), fontPx(13, 400), W::textColor());
    x += clientW;
    const QString status = t.value("status").toString();
    const QString stageName = App::get().stageName(status);
    const QSize ps = pillSize(stageName, 12, true);
    paintPill(p, QRectF(x, r.center().y() - ps.height() / 2.0, qMin(ps.width(), statusW - 6), ps.height()),
              stageName, App::get().stageTone(status), true, 12);
    x += statusW;
    const bool late = App::get().isOverdue(t);
    drawText(p, QRect(x, r.top(), dueW, r.height()), Fmt::due(t), fontPx(12, late ? 700 : 400),
             late ? Tones::fg("red") : W::mutedColor());
    p->restore();
}

QSize ClientDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const
{
    return {300, W::px(40) + 18};
}

void ClientDelegate::paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const QJsonObject c = index.data(Qt::UserRole).toJsonObject();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    paintRowBackground(p, option, 0);
    const QRect r = option.rect.adjusted(12, 0, -12, 0);
    const int av = W::px(36);
    p->drawPixmap(QRect(r.left(), r.center().y() - av / 2, av, av), avatarPixmap(c.value("name").toString(), av));
    const int visits = c.value("visit_count").toInt();
    const QString visitText = visits == 1 ? QStringLiteral("1 visit") : QString("%1 visits").arg(visits);
    const QFont small = fontPx(12, 400);
    const int vw = QFontMetrics(small).horizontalAdvance(visitText) + 4;
    drawText(p, QRect(r.right() - vw, r.top(), vw, r.height()), visitText, small, W::mutedColor(), Qt::AlignVCenter | Qt::AlignRight);
    int right = r.right() - vw - 10;
    const int ready = c.value("ready_count").toInt();
    const int open = c.value("open_count").toInt();
    if (open > 0) {
        const QString text = ready > 0 ? QString("%1 ready").arg(ready) : QString("%1 open").arg(open);
        const QSize ps = pillSize(text, 11, false);
        paintPill(p, QRectF(right - ps.width(), r.center().y() - ps.height() / 2.0, ps.width(), ps.height()), text,
                  ready > 0 ? "green" : "blue", false, 11);
        right -= ps.width() + 10;
    }
    const QRect names(r.left() + av + 12, r.top(), right - r.left() - av - 12, r.height());
    drawText(p, QRect(names.left(), names.top() + 6, names.width(), names.height() / 2 - 4), c.value("name").toString(),
             fontPx(14, 600), W::textColor(), Qt::AlignBottom | Qt::AlignLeft);
    QString sub = Fmt::phone(c.value("phone").toString());
    if (!c.value("tax_id").toString().isEmpty()) sub += (sub.isEmpty() ? "" : " · ") + QString("Tax ID ") + c.value("tax_id").toString();
    drawText(p, QRect(names.left(), names.center().y() + 2, names.width(), names.height() / 2 - 6), sub.isEmpty() ? QString("No phone") : sub,
             small, W::mutedColor(), Qt::AlignTop | Qt::AlignLeft);
    p->restore();
}

QSize DeviceDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const
{
    return {260, W::px(36) + 16};
}

void DeviceDelegate::paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const QJsonObject d = index.data(Qt::UserRole).toJsonObject();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    paintRowBackground(p, option, 0);
    const QRect r = option.rect.adjusted(10, 0, -10, 0);
    const int tile = W::px(32);
    drawTile(p, QRect(r.left(), r.center().y() - tile / 2, tile, tile), d.value("category").toString(), "neutral");
    const QRect names(r.left() + tile + 10, r.top(), r.width() - tile - 10, r.height());
    const QString model = d.value("model").toString().isEmpty() ? App::get().categoryName(d.value("category").toString())
                                                                : d.value("model").toString();
    drawText(p, QRect(names.left(), names.top() + 5, names.width(), names.height() / 2 - 3), model, fontPx(13, 600),
             W::textColor(), Qt::AlignBottom | Qt::AlignLeft);
    QString sub = d.value("serial").toString().isEmpty() ? QString("No serial") : d.value("serial").toString();
    if (!d.value("client_name").toString().isEmpty()) sub += " · " + d.value("client_name").toString();
    drawText(p, QRect(names.left(), names.center().y() + 2, names.width(), names.height() / 2 - 5), sub, fontPx(11, 400),
             W::mutedColor(), Qt::AlignTop | Qt::AlignLeft);
    p->restore();
}
