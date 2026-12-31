#ifndef FIXLY_PAGE_H
#define FIXLY_PAGE_H

#include <QJsonObject>
#include <QTimer>
#include <QWidget>

// Base for every main page. Reloads itself when shown after something
// changed, and batches bursts of live changes into one reload.
class Page : public QWidget {
    Q_OBJECT
public:
    explicit Page(QWidget* parent = nullptr);
    virtual void reload() = 0;
    void markDirty();             // reload now if visible, else when shown

protected:
    void showEvent(QShowEvent* e) override;

private:
    QTimer* m_debounce;
    bool m_dirty = true;
};

// Moving between pages from anywhere in the app.
namespace Nav {
void openTicket(const QString& id);
void openClient(const QString& id);
void openDevice(const QString& id);
// prefill: {"client": {...}, "device": {...}}
void newTicket(const QJsonObject& prefill = {});
void back();
QWidget* window();
}

#endif
