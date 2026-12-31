#include "Page.h"

Page::Page(QWidget* parent) : QWidget(parent), m_debounce(new QTimer(this))
{
    setObjectName("pageRoot");
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(250);
    connect(m_debounce, &QTimer::timeout, this, [this]() {
        m_dirty = false;
        reload();
    });
}

void Page::markDirty()
{
    m_dirty = true;
    if (isVisible())
        m_debounce->start();
}

void Page::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    if (m_dirty)
        m_debounce->start(0);
}
