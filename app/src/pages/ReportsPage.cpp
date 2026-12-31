#include "ReportsPage.h"

#include "App.h"
#include "LineIcons.h"
#include "Widgets.h"

#include <QDate>
#include <QJsonArray>
#include <QLabel>
#include <QLocale>
#include <QPainter>

namespace {

// A horizontal bar with a label and a value, drawn in the theme colors.
class Bar : public QWidget {
public:
    Bar(const QString& label, const QString& value, double fraction, const QString& tone, const QString& icon = QString())
        : m_label(label), m_value(value), m_fraction(qBound(0.0, fraction, 1.0)), m_tone(tone), m_icon(icon)
    {
        setMinimumHeight(W::px(30));
        setAttribute(Qt::WA_TranslucentBackground);
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(W::px(12));
        p.setFont(f);
        const int labelW = qMin(W::px(150), width() / 3);
        int x = 0;
        if (!m_icon.isEmpty()) {
            p.drawPixmap(QRect(0, height() / 2 - 8, 16, 16), LineIcons::pixmap(m_icon, W::mutedColor(), 16));
            x = 22;
        }
        p.setPen(W::textColor());
        p.drawText(QRect(x, 0, labelW - x, height()), Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetrics(f).elidedText(m_label, Qt::ElideRight, labelW - x - 6));
        const int valueW = W::px(110);
        const QRectF track(labelW, height() / 2.0 - 5, width() - labelW - valueW - 8, 10);
        p.setPen(Qt::NoPen);
        p.setBrush(Tones::bg(m_tone));
        p.drawRoundedRect(track, 5, 5);
        p.setBrush(Tones::fg(m_tone));
        if (m_fraction > 0)
            p.drawRoundedRect(QRectF(track.left(), track.top(), qMax(10.0, track.width() * m_fraction), track.height()), 5, 5);
        f.setBold(true);
        p.setFont(f);
        p.setPen(W::textColor());
        p.drawText(QRect(width() - valueW, 0, valueW, height()), Qt::AlignVCenter | Qt::AlignRight, m_value);
    }
private:
    QString m_label, m_value;
    double m_fraction;
    QString m_tone, m_icon;
};

double valueFor(const QJsonArray& rows, const QString& month, const char* key)
{
    for (const QJsonValue& v : rows)
        if (v.toObject().value("month").toString() == month) return v.toObject().value(key).toDouble();
    return 0;
}

} // namespace

ReportsPage::ReportsPage(QWidget* parent) : Page(parent)
{
    m_root = new QVBoxLayout(this);
    m_root->setContentsMargins(24, 18, 24, 18);
    m_root->setSpacing(14);
    auto* header = W::row(10);
    auto* titles = W::column(0);
    titles->addWidget(W::role("Statistics", "pageTitle"));
    titles->addWidget(W::role("How the workshop is doing", "pageSub"));
    header->addLayout(titles, 1);
    m_period = new Segment({"3 months", "6 months", "12 months"});
    m_period->setCurrent(1);
    header->addWidget(m_period, 0, Qt::AlignVCenter);
    m_root->addLayout(header);
    connect(m_period, &Segment::changed, this, &ReportsPage::reload);
}

void ReportsPage::reload()
{
    static const int months[] = {3, 6, 12};
    QUrlQuery q;
    q.addQueryItem("months", QString::number(months[qBound(0, m_period->current(), 2)]));
    q.addQueryItem("tz", QString::number(QDateTime::currentDateTime().offsetFromUtc() / 60));
    const int request = ++m_request;
    App::get().api()->get("/api/v2/reports", q, this, [this, request](const Reply& r) {
        if (request != m_request || !r.ok()) return;
        render(r.json);
    });
}

void ReportsPage::render(const QJsonObject& r)
{
    static const int monthsFor[] = {3, 6, 12};
    const int months = monthsFor[qBound(0, m_period->current(), 2)];
    W::discard(m_body);
    auto* content = new QWidget;
    auto* v = new QVBoxLayout(content);
    v->setContentsMargins(0, 0, 4, 0);
    v->setSpacing(14);

    QStringList keys;
    QDate d = QDate::currentDate();
    for (int i = 0; i < months; ++i) {
        keys.prepend(d.toString("yyyy-MM"));
        d = d.addMonths(-1);
    }
    double received = 0, finished = 0, collected = 0, maxCollected = 0, maxCount = 0;
    for (const QString& k : keys) {
        received += valueFor(r.value("received").toArray(), k, "count");
        finished += valueFor(r.value("finished").toArray(), k, "count");
        const double c = valueFor(r.value("collected").toArray(), k, "amount");
        collected += c;
        maxCollected = qMax(maxCollected, c);
        maxCount = qMax(maxCount, qMax(valueFor(r.value("received").toArray(), k, "count"), valueFor(r.value("finished").toArray(), k, "count")));
    }

    auto* tiles = W::row(12);
    auto tile = [&](const QString& icon, const QString& tone, const QString& value, const QString& label) {
        QFrame* c = W::card(14, 2);
        auto* row = W::row(10);
        auto* dot = new QLabel;
        dot->setFixedSize(36, 36);
        dot->setAlignment(Qt::AlignCenter);
        dot->setPixmap(LineIcons::pixmap(icon, Tones::fg(tone), 19));
        dot->setStyleSheet(QString("background-color:%1;border-radius:18px;").arg(Tones::bg(tone).name()));
        row->addWidget(dot);
        auto* col = W::column(0);
        col->addWidget(W::text(value, 22, 800));
        col->addWidget(W::muted(label, 12));
        row->addLayout(col, 1);
        W::cardLayout(c)->addLayout(row);
        tiles->addWidget(c, 1);
    };
    tile("plus", "blue", QString::number(int(received)), "Devices received");
    tile("check", "green", QString::number(int(finished)), "Devices handed back");
    tile("cash", "green", Fmt::money(collected, false), "Collected · " + App::get().setting("currency", "TND"));
    const double avg = r.value("avg_days").toDouble();
    tile("clock", "amber", avg > 0 ? QString::number(avg, 'f', 1) : QString("—"), "Days on average");
    tile("alert", "red", Fmt::money(r.value("unpaid").toDouble(), false), "Unpaid after pickup");
    v->addLayout(tiles);

    auto* cols = W::row(14);
    QFrame* monthsCard = W::card(16, 8);
    QVBoxLayout* mv = W::cardLayout(monthsCard);
    mv->addWidget(W::text("Money collected per month", 14, 700));
    for (const QString& k : keys) {
        const double c = valueFor(r.value("collected").toArray(), k, "amount");
        const QDate m = QDate::fromString(k + "-01", "yyyy-MM-dd");
        mv->addWidget(new Bar(QLocale(QLocale::English).toString(m, "MMMM yyyy"), Fmt::money(c), maxCollected > 0 ? c / maxCollected : 0, "green"));
    }
    mv->addSpacing(8);
    mv->addWidget(W::text("Received and handed back", 14, 700));
    for (const QString& k : keys) {
        const double a = valueFor(r.value("received").toArray(), k, "count");
        const double b = valueFor(r.value("finished").toArray(), k, "count");
        const QDate m = QDate::fromString(k + "-01", "yyyy-MM-dd");
        mv->addWidget(new Bar(QLocale(QLocale::English).toString(m, "MMMM yyyy"), QString("%1 in · %2 out").arg(int(a)).arg(int(b)),
                              maxCount > 0 ? a / maxCount : 0, "blue"));
    }
    mv->addStretch();
    cols->addWidget(monthsCard, 3);

    auto* right = W::column(14);
    QFrame* catCard = W::card(16, 8);
    QVBoxLayout* cv = W::cardLayout(catCard);
    cv->addWidget(W::text("What you repair most", 14, 700));
    const QJsonArray cats = r.value("categories").toArray();
    const double maxCat = cats.isEmpty() ? 0 : cats.first().toObject().value("count").toDouble();
    if (cats.isEmpty()) cv->addWidget(W::muted("Nothing in this period yet.", 12));
    for (const QJsonValue& cvv : cats) {
        const QJsonObject c = cvv.toObject();
        const QString key = c.value("category").toString();
        cv->addWidget(new Bar(App::get().categoryName(key), QString::number(c.value("count").toInt()),
                              maxCat > 0 ? c.value("count").toDouble() / maxCat : 0, "purple", App::get().categoryIcon(key)));
    }
    cv->addStretch();
    right->addWidget(catCard, 1);
    QFrame* techCard = W::card(16, 8);
    QVBoxLayout* tv = W::cardLayout(techCard);
    tv->addWidget(W::text("Repairs finished by", 14, 700));
    const QJsonArray techs = r.value("technicians").toArray();
    const double maxTech = techs.isEmpty() ? 0 : techs.first().toObject().value("count").toDouble();
    if (techs.isEmpty()) tv->addWidget(W::muted("Tick repairs as done on the ticket page to see this.", 12));
    for (const QJsonValue& t : techs)
        tv->addWidget(new Bar(t.toObject().value("name").toString(), QString::number(t.toObject().value("count").toInt()),
                              maxTech > 0 ? t.toObject().value("count").toDouble() / maxTech : 0, "blue", "user"));
    tv->addStretch();
    right->addWidget(techCard, 1);
    cols->addLayout(right, 2);
    v->addLayout(cols, 1);

    m_body = W::scroll(content);
    m_root->addWidget(m_body, 1);
}
