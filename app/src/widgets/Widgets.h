#ifndef FIXLY_WIDGETS_H
#define FIXLY_WIDGETS_H

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>

// Small building blocks shared by every page, in the POSBox look.
namespace W {

int px(int size);   // scaled by the font size chosen in Appearance

QLabel* text(const QString& t, int size, int weight = 400, const QColor& color = QColor());
QLabel* muted(const QString& t, int size = 12);
QLabel* role(const QString& t, const char* uiRole);
QLabel* icon(const QString& name, const QColor& color, int size = 16);
QLabel* deviceTile(const QString& category, int size, const QString& tone = "neutral");
void setDeviceTile(QLabel* tile, const QString& category, int size, const QString& tone = "neutral");
QLabel* avatar(const QString& name, int size);
QFrame* card(int margin = 14, int spacing = 8);
QVBoxLayout* cardLayout(QFrame* card);
QFrame* hline();
QPushButton* button(const QString& text, const char* style = nullptr, const QString& icon = QString());
QPushButton* quiet(const QString& text, const QString& icon = QString());
QPushButton* round(const QString& icon, const QColor& background = QColor(), const QString& tip = QString());
QLineEdit* search(const QString& placeholder);
QLabel* kpi(const QString& text, const char* objectName = "kpiPill");
QScrollArea* scroll(QWidget* content, bool horizontal = false);
QHBoxLayout* row(int spacing = 8);
QVBoxLayout* column(int spacing = 4);
QWidget* factRow(const QString& label, QLabel** value);
QColor textColor();
QColor mutedColor();
QColor accentColor();
QColor lineColor();
QColor selectionColor();
// Hides a replaced piece of a page right away and deletes it later.
void discard(QWidget* w);

} // namespace W

// A row or card that reacts to clicks and hover. Unlike a QPushButton with a
// layout inside, it sizes itself from its contents.
class Clickable : public QFrame {
    Q_OBJECT
public:
    explicit Clickable(QWidget* parent = nullptr);
signals:
    void clicked();
protected:
    void mouseReleaseEvent(QMouseEvent* e) override;
    void enterEvent(QEnterEvent* e) override;
    void leaveEvent(QEvent* e) override;
    void paintEvent(QPaintEvent* e) override;
private:
    bool m_hover = false;
};

// A rounded label with a tone, like POSBox's table pills.
class Pill : public QWidget {
public:
    Pill(const QString& text, const QString& tone, bool dot = false, int size = 12, QWidget* parent = nullptr);
    void set(const QString& text, const QString& tone);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QString m_text, m_tone;
    bool m_dot;
    int m_size;
};

// Received → In Progress → Waiting → Ready → Picked Up.
class Stepper : public QWidget {
public:
    explicit Stepper(QWidget* parent = nullptr);
    void set(const QStringList& steps, int current, bool cancelled = false);
    QSize sizeHint() const override { return {400, W::px(58)}; }
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QStringList m_steps;
    int m_current = 0;
    bool m_cancelled = false;
};

// Lays children out left to right and wraps onto new lines.
class FlowLayout : public QLayout {
public:
    explicit FlowLayout(QWidget* parent = nullptr, int spacing = 6);
    ~FlowLayout() override;
    void addItem(QLayoutItem* item) override;
    int count() const override { return m_items.size(); }
    QLayoutItem* itemAt(int i) const override { return m_items.value(i); }
    QLayoutItem* takeAt(int i) override;
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return doLayout(QRect(0, 0, width, 0), true); }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override;
    void setGeometry(const QRect& rect) override;
private:
    int doLayout(const QRect& rect, bool testOnly) const;
    QList<QLayoutItem*> m_items;
    int m_spacing;
};

// Pill-shaped choice buttons (POSBox "discount chips"). Single or multiple choice.
class Chips : public QWidget {
    Q_OBJECT
public:
    Chips(bool multiple, QWidget* parent = nullptr);
    QPushButton* add(const QString& value, const QString& label, const QPixmap& icon = QPixmap());
    void clear();
    QStringList selected() const;
    QString current() const;
    void setSelected(const QStringList& values);
    void setCurrent(const QString& value);
signals:
    void changed();
private:
    bool m_multiple;
    FlowLayout* m_flow;
    QList<QPushButton*> m_buttons;
};

// The segmented control used for filters and tabs.
class Segment : public QWidget {
    Q_OBJECT
public:
    explicit Segment(const QStringList& items, QWidget* parent = nullptr);
    int current() const { return m_current; }
    void setCurrent(int i);
    void setItemVisible(int i, bool visible);
signals:
    void changed(int index);
private:
    QList<QPushButton*> m_buttons;
    int m_current = 0;
};

// Toast in the bottom-right corner of a window; fades away by itself.
namespace Toast {
void show(QWidget* window, const QString& title, const QString& subtitle = QString(),
          const QString& tone = "green", const QString& icon = "check");
// A toast that does something when clicked (e.g. opens the ticket).
void action(QWidget* window, const QString& title, const QString& subtitle, const QString& tone, const QString& icon,
            std::function<void()> onClick);
void error(QWidget* window, const QString& message);
}

// Paints one ticket row: device tile, model and number, problem, client,
// stage pill and due date. The ticket JSON sits in Qt::UserRole.
class TicketDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    static constexpr int FlashRole = Qt::UserRole + 1;
};

// One client row: avatar, name, phone, open-job pill and visit count.
class ClientDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

// A device row (Devices page and side panels).
class DeviceDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

void paintPill(QPainter* p, const QRectF& rect, const QString& text, const QString& tone, bool dot, int size);
QSize pillSize(const QString& text, int size, bool dot);

#endif
