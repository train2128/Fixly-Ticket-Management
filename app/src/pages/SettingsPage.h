#ifndef FIXLY_SETTINGSPAGE_H
#define FIXLY_SETTINGSPAGE_H

#include "Page.h"

class QStackedWidget;
class QVBoxLayout;
class Segment;

// Everything that makes Fixly fit the shop: stages and rules, repair
// templates and device types, shop details, data and backups,
// and this computer's appearance.
class SettingsPage : public Page {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget* parent = nullptr);
    void reload() override;
    void showAppearance();

private:
    enum Tab { Workflow, Templates, Shop, Data, Appearance };
    QWidget* tabWorkflow();
    QWidget* tabTemplates();
    QWidget* tabShop();
    QWidget* tabData();
    QWidget* tabAppearance();
    void rebuild(int tab);
    void saveSetting(const QString& key, const QString& value);

    Segment* m_tabs;
    QStackedWidget* m_stack;
    QList<std::function<QWidget*()>> m_builders;
};

#endif
