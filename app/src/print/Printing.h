#ifndef FIXLY_PRINTING_H
#define FIXLY_PRINTING_H

#include <QJsonObject>

class QWidget;

// Printouts, shown in a print preview first. Paper (A4, A5 or an 80 mm
// receipt printer) and the shop details come from Settings → Shop & printing.
namespace Printing {
// Given to the client when the device comes in, with a tear-off label for the device.
void ticketTag(QWidget* parent, const QJsonObject& ticket);        // full ticket JSON
// The repair report: every stage with its time and notes, the work done and the outcome.
void repairReport(QWidget* parent, const QJsonObject& ticket);     // full ticket JSON
// Everything a device has been through.
void deviceHistory(QWidget* parent, const QJsonObject& device);    // /devices/:id answer
}

#endif
