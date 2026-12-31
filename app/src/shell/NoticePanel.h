#ifndef FIXLY_NOTICEPANEL_H
#define FIXLY_NOTICEPANEL_H

#include <QFrame>

class QVBoxLayout;

// The list that drops down from the bell.
class NoticePanel : public QFrame {
public:
    explicit NoticePanel(QWidget* parent = nullptr);
    void popup(const QPoint& at);

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    void rebuild();
    QVBoxLayout* m_list;
    QWidget* m_listHost;
};

#endif
