#ifndef FIXLY_REPORTSPAGE_H
#define FIXLY_REPORTSPAGE_H

#include "Page.h"

class QVBoxLayout;
class Segment;

// Simple numbers for the shop: devices received and finished, money
// collected per month, what you repair most, who finished what.
class ReportsPage : public Page {
    Q_OBJECT
public:
    explicit ReportsPage(QWidget* parent = nullptr);
    void reload() override;

private:
    void render(const QJsonObject& r);

    Segment* m_period;
    QVBoxLayout* m_root;
    QWidget* m_body = nullptr;
    int m_request = 0;
};

#endif
