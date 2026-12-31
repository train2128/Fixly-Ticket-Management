#include "Printing.h"

#include "App.h"

#include <QJsonArray>
#include <QPageLayout>
#include <QPageSize>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QAbstractTextDocumentLayout>
#include <QTextDocument>

namespace {

// Ink colors: dark grey text, one accent, soft fills that survive a mono printer.
const char* kInk = "#1f2430";
const char* kMuted = "#6b7280";
const char* kLine = "#d6d9de";
const char* kFill = "#f3f4f6";

QString esc(const QString& s) { return s.toHtmlEscaped().replace('\n', "<br>"); }

QString paper() { return App::get().setting("paper", "a4"); }
bool receipt() { return paper() == "80mm"; }

QString dateTime(const QString& iso)
{
    const QDateTime d = Fmt::local(iso);
    // A no-break space keeps the date and the time on one line.
    return d.isValid() ? d.toString("dd/MM/yyyy") + QChar(0x00A0) + d.toString("HH:mm") : QString("—");
}

QString deviceName(const QJsonObject& t)
{
    const QString model = t.value("model").toString();
    return model.isEmpty() ? App::get().categoryName(t.value("category").toString()) : model;
}

QString styles()
{
    return QString(
               "body { color:%1; }"
               "h1 { font-size:20pt; font-weight:700; margin:0; }"
               ".big { font-size:22pt; font-weight:800; }"
               ".muted { color:%2; }"
               ".cap { color:%2; font-size:8pt; font-weight:700; letter-spacing:1px; }"
               ".value { font-size:11pt; font-weight:600; }"
               "td { vertical-align:top; }"
               "th { text-align:left; color:%2; font-size:8.5pt; font-weight:700; padding:4px 6px; border-bottom:1px solid %3; }"
               ".row td { padding:5px 6px; border-bottom:1px solid %3; }"
               ".right { text-align:right; }"
               ".when { white-space:nowrap; color:%2; }")
        .arg(kInk, kMuted, kLine);
}

// Shop on the left, document title and number on the right.
QString header(const QString& title, const QString& number, const QString& sub)
{
    App& a = App::get();
    QString shop = QString("<h1>%1</h1>").arg(esc(a.setting("shop_name")));
    QStringList contact;
    if (!a.setting("shop_address").isEmpty()) contact << esc(a.setting("shop_address"));
    if (!a.setting("shop_phone").isEmpty()) contact << esc(a.setting("shop_phone"));
    if (!contact.isEmpty()) shop += QString("<div class='muted'>%1</div>").arg(contact.join(" &nbsp;·&nbsp; "));
    if (receipt()) {
        return QString("<div align='center'>%1<br><span class='cap'>%2</span><br><span class='big'>%3</span><br>"
                       "<span class='muted'>%4</span></div><hr>").arg(shop, esc(title), esc(number), esc(sub));
    }
    return QString("<table width='100%' cellspacing='0' cellpadding='0'><tr>"
                   "<td width='60%'>%1</td>"
                   "<td width='40%' align='right'><span class='cap'>%2</span><br><span class='big'>%3</span><br>"
                   "<span class='muted'>%4</span></td></tr></table>"
                   "<table width='100%' cellspacing='0' cellpadding='0'><tr><td height='10' style='border-bottom:2px solid %5'></td></tr></table><br>")
        .arg(shop, esc(title), esc(number), esc(sub), kInk);
}

// A grey box with a small caption and rows of label / value.
QString box(const QString& caption, const QList<QPair<QString, QString>>& rows)
{
    QString h = QString("<table width='100%' cellspacing='0' cellpadding='8' bgcolor='%1'><tr><td>"
                        "<div class='cap'>%2</div><table width='100%' cellspacing='0' cellpadding='2'>")
                    .arg(kFill, esc(caption));
    for (const auto& r : rows) {
        if (r.second.isEmpty()) continue;
        h += QString("<tr><td class='muted' width='38%'>%1</td><td class='value'>%2</td></tr>").arg(esc(r.first), esc(r.second));
    }
    return h + "</table></td></tr></table>";
}

QString twoBoxes(const QString& left, const QString& right)
{
    if (receipt()) return left + "<br>" + right;
    return QString("<table width='100%' cellspacing='0' cellpadding='0'><tr><td width='49%'>%1</td><td width='2%'></td>"
                   "<td width='49%'>%2</td></tr></table>").arg(left, right);
}

QString clientBox(const QJsonObject& t)
{
    return box("CLIENT", {{"Name", t.value("client_name").toString()},
                          {"Phone", Fmt::phone(t.value("client_phone").toString())}});
}

QString deviceBox(const QJsonObject& t)
{
    QStringList acc;
    for (const QJsonValue& v : t.value("accessories").toArray()) acc << v.toString();
    return box("DEVICE", {{"Type", App::get().categoryName(t.value("category").toString())},
                          {"Model", t.value("model").toString()},
                          {"Serial / IMEI", t.value("serial").toString()},
                          {"Left with it", acc.isEmpty() ? QString("Nothing") : acc.join(", ")},
                          {"Condition", t.value("condition").toString()}});
}

QString section(const QString& title) { return QString("<br><div class='cap'>%1</div>").arg(esc(title)); }

QString paragraph(const QString& text)
{
    return QString("<table width='100%' cellspacing='0' cellpadding='8' bgcolor='%1'><tr><td>%2</td></tr></table>")
        .arg(kFill, esc(text.isEmpty() ? QString("—") : text));
}

QString linesTable(const QJsonObject& t, bool showDone)
{
    const QJsonArray lines = t.value("lines").toArray();
    QString h = "<table width='100%' cellspacing='0' cellpadding='0'><tr>";
    if (showDone) h += "<th width='8%'></th>";
    h += "<th>Repair / part</th><th class='right' width='25%'>Price</th></tr>";
    if (lines.isEmpty())
        h += QString("<tr class='row'><td colspan='3' class='muted'>No repairs listed</td></tr>");
    for (const QJsonValue& v : lines) {
        const QJsonObject l = v.toObject();
        h += "<tr class='row'>";
        if (showDone) h += QString("<td>%1</td>").arg(l.value("done").toBool() ? "&#10003;" : "&ndash;");
        h += QString("<td>%1</td><td class='right'>%2</td></tr>").arg(esc(l.value("description").toString()),
                                                                 esc(Fmt::money(l.value("price").toDouble())));
    }
    return h + "</table>";
}

QString totals(const QJsonObject& t, const QString& firstLabel)
{
    const double total = t.value("total").toDouble();
    const double paid = t.value("paid").toDouble();
    return QString("<table width='100%' cellspacing='0' cellpadding='4'>"
                   "<tr><td width='60%'></td><td class='muted'>%1</td><td class='right'>%2</td></tr>"
                   "<tr><td></td><td class='muted'>Paid</td><td class='right'>%3</td></tr>"
                   "<tr><td></td><td style='font-weight:700;font-size:12pt;border-top:1px solid %6'>%4</td>"
                   "<td class='right' style='font-weight:800;font-size:12pt;border-top:1px solid %6'>%5</td></tr></table>")
        .arg(esc(firstLabel), esc(Fmt::money(total)), esc(Fmt::money(paid)),
             total - paid < -0.0005 ? QString("Overpaid") : QString("Left to pay"), esc(Fmt::money(qAbs(total - paid))), kInk);
}

QString signatures()
{
    if (receipt()) return "<br><br>Client signature: ____________________";
    return QString("<br><br><table width='100%' cellspacing='0' cellpadding='0'><tr>"
                   "<td width='45%' style='border-top:1px solid %1'><span class='muted'>Client signature</span></td><td width='10%'></td>"
                   "<td width='45%' style='border-top:1px solid %1'><span class='muted'>Shop</span></td></tr></table>").arg(kInk);
}

QString footer()
{
    const QString f = App::get().setting("shop_footer");
    return f.isEmpty() ? QString() : QString("<br><div align='center' class='muted'>%1</div>").arg(esc(f));
}

void preview(QWidget* parent, const QString& body, const QString& title)
{
    QPrinter printer(QPrinter::HighResolution);
    if (receipt()) {
        printer.setPageSize(QPageSize(QSizeF(80, 297), QPageSize::Millimeter, "Receipt 80 mm"));
        printer.setPageMargins(QMarginsF(4, 4, 4, 4), QPageLayout::Millimeter);
    } else {
        printer.setPageSize(QPageSize(paper() == "a5" ? QPageSize::A5 : QPageSize::A4));
        printer.setPageMargins(QMarginsF(14, 12, 14, 12), QPageLayout::Millimeter);
    }
    printer.setDocName(title);
    QPrintPreviewDialog dialog(&printer, parent);
    dialog.setWindowTitle(title);
    dialog.resize(900, 1000);
    const QString html = "<html><body>" + body + "</body></html>";
    QObject::connect(&dialog, &QPrintPreviewDialog::paintRequested, &dialog, [html](QPrinter* p) {
        QTextDocument doc;
        doc.setDefaultStyleSheet(styles());
        QFont f("Noto Sans");
        f.setStyleHint(QFont::SansSerif);
        f.setPointSizeF(receipt() ? 8.5 : paper() == "a5" ? 9.5 : 10.5);
        doc.setDefaultFont(f);
        doc.setDocumentMargin(0);
        // Lay the document out on the printer itself so point sizes are exact on
        // paper; with a page size set, print() adds no margins of its own.
        doc.documentLayout()->setPaintDevice(p);
        doc.setHtml(html);
        doc.setPageSize(p->pageLayout().paintRectPixels(p->resolution()).size());
        doc.print(p);
    });
    dialog.exec();
}

} // namespace

namespace Printing {

void ticketTag(QWidget* parent, const QJsonObject& t)
{
    QString h = header("REPAIR TICKET", t.value("number").toString(),
                       "Received " + dateTime(t.value("received_at").toString()));
    h += twoBoxes(clientBox(t), deviceBox(t));
    h += section("PROBLEM REPORTED");
    h += paragraph(t.value("problem").toString());
    h += section("PLANNED REPAIRS");
    h += linesTable(t, false);
    h += totals(t, "Estimated total");
    const QString due = t.value("due_at").toString();
    h += section("READY BY");
    h += paragraph(due.isEmpty() ? QString("We'll call you when it's ready.")
                                 : Fmt::local(due).toString("dddd dd/MM/yyyy 'at' HH:mm"));
    h += footer();
    h += signatures();
    if (!receipt()) {
        // Tear-off label to keep with the device.
        h += QString("<br><br><div align='center' class='muted'>&#9986; - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -</div><br>"
                     "<table width='100%' cellspacing='0' cellpadding='2' bgcolor='%1'><tr><td>"
                     "<table width='100%' cellspacing='0' cellpadding='10' bgcolor='#ffffff'><tr>"
                     "<td width='35%'><span class='cap'>TICKET</span><br><span class='big'>%2</span></td>"
                     "<td><span class='value'>%3</span><br>%4<br><span class='muted'>%5</span></td></tr></table>"
                     "</td></tr></table>")
                 .arg(kInk, esc(t.value("number").toString()), esc(t.value("client_name").toString()),
                      esc(Fmt::phone(t.value("client_phone").toString())), esc(deviceName(t) + " · " + t.value("problem").toString()));
    }
    preview(parent, h, "Ticket " + t.value("number").toString());
}

void repairReport(QWidget* parent, const QJsonObject& t)
{
    App& a = App::get();
    const QString status = t.value("status").toString();
    const QString kind = a.stageKind(status);
    const bool closed = !t.value("closed_at").toString().isEmpty();
    QString outcome = kind == "ready" ? QString("REPAIRED") : kind == "cancelled" ? QString("NOT REPAIRABLE") : QString("IN PROGRESS");
    const QString color = kind == "ready" ? "#1e8e3e" : kind == "cancelled" ? "#c0392b" : "#2f6db5";

    // When did it reach its outcome? The last status change into a ready / cancelled stage.
    QJsonArray history = t.value("history").toArray();   // newest first
    QString finishedAt;
    for (const QJsonValue& v : history) {
        const QJsonObject e = v.toObject();
        if (e.value("action").toString() == "status" && (kind == "ready" || kind == "cancelled")
            && e.value("details").toString().endsWith(a.stageName(status))) {
            finishedAt = e.value("at").toString();
            break;
        }
    }

    QString h = header("REPAIR REPORT", t.value("number").toString(), "Printed " + QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm"));
    // Outcome strip
    QString summary = QString("<table width='100%' cellspacing='0' cellpadding='10' bgcolor='%1'><tr>"
                              "<td width='34%'><span class='cap'>OUTCOME</span><br><span style='font-size:15pt;font-weight:800;color:%2'>%3</span></td>")
                          .arg(kFill, color, outcome);
    auto cell = [](const QString& cap, const QString& value) {
        return QString("<td><span class='cap'>%1</span><br><span class='value' style='white-space:nowrap'>%2</span></td>").arg(esc(cap), esc(value));
    };
    summary += cell("RECEIVED", dateTime(t.value("received_at").toString()));
    summary += cell(kind == "cancelled" ? "DIAGNOSED" : "FINISHED", finishedAt.isEmpty() ? QString("—") : dateTime(finishedAt));
    summary += cell("HANDED BACK", closed ? dateTime(t.value("closed_at").toString()) : QString("—"));
    summary += "</tr></table><br>";
    h += summary;
    h += twoBoxes(clientBox(t), deviceBox(t));
    h += section("PROBLEM REPORTED BY THE CLIENT");
    h += paragraph(t.value("problem").toString());

    // Timeline, oldest first: stages with their notes, notes, finished repairs.
    h += section("WHAT HAPPENED");
    h += "<table width='100%' cellspacing='0' cellpadding='0'><tr><th width='24%'>When</th><th width='22%'>Step</th><th>Details</th></tr>";
    for (int i = history.size() - 1; i >= 0; --i) {
        const QJsonObject e = history[i].toObject();
        const QString action = e.value("action").toString();
        QString step, details;
        if (action == "received") { step = "Received"; details = e.value("details").toString(); }
        else if (action == "status") {
            const QString d = e.value("details").toString();
            step = d.contains("→") ? d.section("→", 1).trimmed() : d;
            details = e.value("note").toString();
        }
        else if (action == "note") { step = "Note"; details = e.value("details").toString(); }
        else if (action == "pickup") { step = "Handed back"; details = e.value("note").toString().isEmpty() ? e.value("details").toString() : e.value("note").toString(); }
        else if (action == "import") { step = "Imported"; details = e.value("details").toString(); }
        else continue;   // edits, prices and payments stay out of the client's report
        h += QString("<tr class='row'><td class='when'>%1</td><td style='font-weight:600'>%2</td><td>%3</td></tr>")
                 .arg(esc(dateTime(e.value("at").toString())), esc(step), esc(details.isEmpty() ? QString("") : details));
    }
    h += "</table>";

    h += section("WORK AND PARTS");
    h += linesTable(t, true);
    h += totals(t, "Total");
    const int warranty = t.value("warranty_days").toInt();
    if (kind == "ready" && warranty > 0) {
        const QDateTime from = closed ? Fmt::local(t.value("closed_at").toString()) : QDateTime();
        h += section("WARRANTY");
        h += paragraph(from.isValid() ? QString("%1 days on the work done, until %2.").arg(warranty).arg(from.addDays(warranty).toString("dd/MM/yyyy"))
                                      : QString("%1 days on the work done, from the day the device is handed back.").arg(warranty));
    }
    h += QString("<br><div align='center' class='muted'>Thank you for trusting %1 with your device.</div>").arg(esc(a.setting("shop_name")));
    h += signatures();
    preview(parent, h, "Repair report " + t.value("number").toString());
}

void deviceHistory(QWidget* parent, const QJsonObject& data)
{
    App& a = App::get();
    const QJsonObject d = data.value("device").toObject();
    const QJsonObject c = data.value("client").toObject();
    QString h = header("DEVICE HISTORY", d.value("model").toString().isEmpty() ? a.categoryName(d.value("category").toString())
                                                                              : d.value("model").toString(),
                       d.value("serial").toString().isEmpty() ? QString() : "Serial " + d.value("serial").toString());
    h += box("OWNER", {{"Name", c.value("name").toString()}, {"Phone", Fmt::phone(c.value("phone").toString())}});
    h += section("REPAIRS");
    h += "<table width='100%' cellspacing='0' cellpadding='0'><tr><th width='16%'>Ticket</th><th width='18%'>Date</th><th>Problem and work</th><th class='right' width='18%'>Total</th></tr>";
    for (const QJsonValue& v : data.value("tickets").toArray()) {
        const QJsonObject t = v.toObject();
        QStringList items;
        for (const QJsonValue& l : t.value("lines").toArray()) items << l.toObject().value("description").toString();
        h += QString("<tr class='row'><td style='font-weight:600'>%1</td><td class='muted'>%2</td><td>%3<br><span class='muted'>%4</span></td>"
                     "<td class='right'>%5</td></tr>")
                 .arg(esc(t.value("number").toString()), esc(Fmt::day(t.value("received_at").toString())), esc(t.value("problem").toString()),
                      esc(items.join(", ")), esc(Fmt::money(t.value("total").toDouble())));
    }
    h += "</table>" + footer();
    preview(parent, h, "Device history");
}

} // namespace Printing
