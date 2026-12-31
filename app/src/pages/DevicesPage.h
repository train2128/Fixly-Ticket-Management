#ifndef FIXLY_DEVICESPAGE_H
#define FIXLY_DEVICESPAGE_H

#include "Page.h"

class QFrame;
class QLineEdit;
class QListView;
class QStandardItemModel;
class QVBoxLayout;

// The old Tracker, built around devices: search by serial, model, client or
// phone, then read the device's whole repair life with its warranty.
class DevicesPage : public Page {
    Q_OBJECT
public:
    explicit DevicesPage(QWidget* parent = nullptr);
    void reload() override;
    void openDevice(const QString& id);

private:
    void loadDevice(const QString& id);
    void render(const QJsonObject& data);
    void showEmpty(const QString& message);

    QLineEdit* m_search;
    QListView* m_list;
    QStandardItemModel* m_model;
    QFrame* m_detail;
    QVBoxLayout* m_detailLayout;
    QWidget* m_detailBody = nullptr;
    QString m_selected;
    QJsonObject m_data;
    int m_request = 0;
    int m_detailRequest = 0;
};

#endif
