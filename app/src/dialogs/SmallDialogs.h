#ifndef FIXLY_SMALLDIALOGS_H
#define FIXLY_SMALLDIALOGS_H

#include <QJsonObject>
#include <QString>
#include <functional>

class QWidget;

// The small POSBox-style windows used across the app. Each one talks to the
// local database itself and calls `done` after a successful save.
namespace Dialogs {

bool confirm(QWidget* parent, const QString& title, const QString& text,
             const QString& action = "Delete", bool danger = true);
void info(QWidget* parent, const QString& title, const QString& text);
void error(QWidget* parent, const QString& title, const QString& text);

// The name shown in the history. Returns true when saved.
bool changeMyName(QWidget* parent);

void editClient(QWidget* parent, const QJsonObject& client, std::function<void(const QJsonObject&)> done);
void addPayment(QWidget* parent, const QJsonObject& ticket, std::function<void(const QJsonObject&)> done);
void payments(QWidget* parent, const QJsonObject& ticket, std::function<void(const QJsonObject&)> done);
void pickup(QWidget* parent, const QJsonObject& ticket, std::function<void(const QJsonObject&)> done);
void editTicket(QWidget* parent, const QJsonObject& ticket, std::function<void(const QJsonObject&)> done);
// Moves a ticket to another stage with an optional note for the repair report.
// Repaired / unrepairable then offers to print the report.
void moveStage(QWidget* parent, const QJsonObject& ticket, const QString& stageKey,
               std::function<void(const QJsonObject&)> done);
// "I called the client": they'll come (and when) or no answer.
void contactClient(QWidget* parent, const QJsonObject& ticket, std::function<void(const QJsonObject&)> done);
// A free note on the ticket; it shows in the history and the repair report.
void addNote(QWidget* parent, const QJsonObject& ticket, std::function<void()> done);
void editLinePrice(QWidget* parent, const QJsonObject& line, std::function<void(const QJsonObject&)> done);

void editStage(QWidget* parent, const QJsonObject& stage, std::function<void()> done);
void editCategory(QWidget* parent, const QJsonObject& category, std::function<void()> done);
void editTemplate(QWidget* parent, const QJsonObject& tmpl, std::function<void()> done);

void showPhoto(QWidget* parent, const QJsonObject& photo, const QJsonObject& ticket,
               std::function<void(const QJsonObject&)> changed);

} // namespace Dialogs

#endif
