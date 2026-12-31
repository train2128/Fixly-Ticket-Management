#include "LocalSettings.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace {
LocalSettings& cache()
{
    static LocalSettings s;
    return s;
}
bool& cached()
{
    static bool c = false;
    return c;
}
} // namespace

QString LocalSettings::filePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + "/fixly.ini";
}

LocalSettings LocalSettings::load()
{
    if (cached())
        return cache();
    QSettings f(filePath(), QSettings::IniFormat);
    LocalSettings s;
    s.colorScheme = f.value("look/color_scheme", "dark").toString();
    s.fontSize = f.value("look/font_size", "small").toString();
    s.animationsEnabled = f.value("look/animations", true).toBool();
    s.notificationSound = f.value("look/notification_sound", true).toBool();
    cache() = s;
    cached() = true;
    return s;
}

bool LocalSettings::save() const
{
    QSettings f(filePath(), QSettings::IniFormat);
    f.setValue("look/color_scheme", colorScheme);
    f.setValue("look/font_size", fontSize);
    f.setValue("look/animations", animationsEnabled);
    f.setValue("look/notification_sound", notificationSound);
    f.sync();
    cache() = *this;
    cached() = true;
    return f.status() == QSettings::NoError;
}
