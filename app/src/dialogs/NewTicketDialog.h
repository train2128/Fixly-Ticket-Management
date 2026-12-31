#ifndef FIXLY_NEWTICKETDIALOG_H
#define FIXLY_NEWTICKETDIALOG_H

#include "ModernDialog.h"

#include <QJsonArray>
#include <QJsonObject>

class Chips;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimeEdit;
class QTimer;
class QVBoxLayout;

// "Receive a device" (option 1): one page, with the client's history
// appearing on the right as soon as the phone number is recognised.
class NewTicketDialog : public ModernDialog {
public:
    explicit NewTicketDialog(const QJsonObject& prefill, QWidget* parent = nullptr);
    QJsonObject created() const { return m_created; }

private:
    void buildTypes();
    void chooseType(const QString& key);
    void lookupPhone();
    void attachSuggestions(QLineEdit* field, bool byPhone);
    void useClient(const QJsonObject& client);
    void showClient(const QJsonObject& answer);
    void pickDevice(const QJsonObject& device);
    void addLine(const QString& description, double price);
    void updateTotal();
    void submit();
    QWidget* field(const QString& label, QWidget* w);
    QWidget* pair(const QString& l1, QWidget* w1, const QString& l2, QWidget* w2);

    QVBoxLayout* m_form;
    QVBoxLayout* m_side;
    QWidget* m_sideBody = nullptr;
    QLineEdit* m_phone;
    QLineEdit* m_name;
    Chips* m_types;
    QString m_type;
    QLineEdit* m_model;
    QLineEdit* m_serial;
    QLineEdit* m_problem;
    Chips* m_accessories;
    QLineEdit* m_otherItems;
    QLineEdit* m_condition;
    QLineEdit* m_unlock;
    QVBoxLayout* m_lines;
    QLineEdit* m_lineInput;
    QLineEdit* m_advance;
    QComboBox* m_dueChoice;
    QWidget* m_dueRow;
    QDateEdit* m_dueDate;
    QTimeEdit* m_dueTime;
    QLabel* m_total;
    QLabel* m_error;
    QPushButton* m_main;
    QTimer* m_lookupTimer;
    int m_suggest = 0;

    QString m_clientId;
    QString m_deviceId;
    QJsonObject m_created;
    struct LineRow { QWidget* row; QLineEdit* desc; QLineEdit* price; };
    QList<LineRow> m_rows;
    double m_shownTotal = 0;
    int m_lookup = 0;
};

#endif
