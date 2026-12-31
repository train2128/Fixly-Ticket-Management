#ifndef FIXLY_BOARDPAGE_H
#define FIXLY_BOARDPAGE_H

#include "Page.h"

#include <QHash>
#include <QJsonArray>

class QFrame;
class QLabel;
class QLineEdit;
class QVBoxLayout;

// "Bench focus": the jobs being repaired now as large cards with their planned
// repairs, last note and outcome buttons; beside them Next up, Waiting and
// To pick up. Rows can be dragged onto the bench or another list.
class BoardPage : public Page {
    Q_OBJECT
public:
    explicit BoardPage(QWidget* parent = nullptr);
    void reload() override;

private:
    void render();
    QWidget* benchCard(const QJsonObject& t);
    QWidget* sideRow(const QJsonObject& t, const QString& section);
    QFrame* section(const QString& title, const QString& tone, const QString& dropStage, const QList<QJsonObject>& rows,
                    const QString& key, const QString& empty);
    void move(const QJsonObject& t, const QString& stage);
    void moveById(const QString& id, const QString& stage);
    QJsonObject summary(const QString& id) const;

    QLineEdit* m_search;
    QLabel* m_benchTitle;
    QVBoxLayout* m_bench;
    QVBoxLayout* m_side;
    QJsonArray m_tickets;
    QHash<QString, QJsonObject> m_details;   // full tickets of the bench and waiting jobs
    int m_request = 0;
};

#endif
