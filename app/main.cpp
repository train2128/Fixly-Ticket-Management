// Fixly - Ticket Management: repair tickets for one shop on one computer. No server,
// no account: the data is a SQLite file in the user's data folder.
#include "Animations.h"
#include "App.h"
#include "MainWindow.h"
#include "MessageDialog.h"
#include "StyleManager.h"

#include <QApplication>
#include <QPointer>

int main(int argc, char* argv[])
{
    QApplication::setOrganizationName("Fixly");
    QApplication::setApplicationName("Ticket Management");   // data in <data>/Fixly/Ticket Management
    QApplication::setDesktopFileName("fixly-ticket-management");
    QApplication app(argc, argv);
    QApplication::setApplicationVersion(FIXLY_VERSION);
    QApplication::setApplicationDisplayName("Fixly - Ticket Management");
    QApplication::setWindowIcon(QIcon(":/icons/icon_colored.png"));
    QApplication::setStyle("Fusion");
    StyleManager::applyToApplication();
    Animations::install();

    QString error;
    if (!App::get().api()->open(&error)) {
        MessageDialog m(MessageDialog::Kind::Error, "Fixly can't open its database", error);
        m.exec();
        return 1;
    }

    QPointer<MainWindow> window;
    std::function<void(bool)> open = [&](bool appearance) {
        if (window) window->deleteLater();
        window = new MainWindow;
        QObject::connect(window, &MainWindow::rebuildRequested, &app, [&]() { open(true); }, Qt::QueuedConnection);
        window->showMaximized();
        if (appearance) window->showAppearance();
    };

    App::get().loadBootstrap(&app, [&](bool ok, const QString& err) {
        if (!ok) {
            MessageDialog m(MessageDialog::Kind::Error, "Fixly can't start", err);
            m.exec();
            app.exit(1);
            return;
        }
        open(false);
    });
    return app.exec();
}
