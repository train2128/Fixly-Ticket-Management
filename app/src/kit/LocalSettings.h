#ifndef LOCALSETTINGS_H
#define LOCALSETTINGS_H

#include <QString>

// How the app looks on this computer. The shop's data and settings live in
// the database. Same member names as POSBox's LocalSettings so the shared UI
// kit reads them unchanged.
class LocalSettings
{
public:
    QString colorScheme = "dark";   // dark | light
    QString fontSize = "small";     // small | medium | large
    QString backgroundColor;
    QString backgroundImage;
    QString backgroundScale = "cover";
    int backgroundDim = 0;
    bool animationsEnabled = true;
    bool notificationSound = true;   // chime for new notifications

    static LocalSettings load();   // cached until save()
    bool save() const;
    static QString filePath();
};

#endif
