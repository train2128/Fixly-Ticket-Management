#include "Sound.h"

#include "LocalSettings.h"

#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QtMath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {

QString chimePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString path = dir + "/notify-chime-v1.wav";
    if (QFile::exists(path)) return path;

    // Two soft bell notes (A5 then E6), each a sine with a touch of overtone
    // and a quick fade, 0.7 s in all.
    constexpr int rate = 44100;
    const int samples = int(rate * 0.7);
    QByteArray pcm;
    pcm.reserve(samples * 2);
    QDataStream pcmOut(&pcm, QIODevice::WriteOnly);
    pcmOut.setByteOrder(QDataStream::LittleEndian);
    auto note = [](double t, double start, double freq) {
        if (t < start) return 0.0;
        const double x = t - start;
        const double attack = qMin(1.0, x / 0.006);
        const double env = attack * qExp(-x / 0.16);
        return env * (qSin(2 * M_PI * freq * x) + 0.25 * qSin(2 * M_PI * freq * 2 * x) + 0.08 * qSin(2 * M_PI * freq * 3 * x));
    };
    for (int i = 0; i < samples; ++i) {
        const double t = double(i) / rate;
        const double v = 0.30 * note(t, 0.0, 880.0) + 0.30 * note(t, 0.13, 1318.5);
        pcmOut << qint16(qBound(-32767.0, v * 32767.0, 32767.0));
    }

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return QString();
    QDataStream out(&f);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + pcm.size());
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << quint32(pcm.size());
    out.writeRawData(pcm.constData(), pcm.size());
    f.close();
    return path;
}

} // namespace

namespace Sound {

void notify(bool force)
{
    if (!force && !LocalSettings::load().notificationSound) return;
    static qint64 last = 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!force && now - last < 3000) return;   // one chime for a burst
    last = now;
    const QString path = chimePath();
    if (path.isEmpty()) return;
#ifdef Q_OS_WIN
    PlaySoundW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
#else
    static QString player;
    static QStringList args;
    if (player.isEmpty()) {
#ifdef Q_OS_MACOS
        player = QStandardPaths::findExecutable("afplay");
#else
        for (const char* p : {"pw-play", "paplay", "aplay"}) {
            player = QStandardPaths::findExecutable(p);
            if (!player.isEmpty()) {
                if (QString(p) == "aplay") args = {"-q"};
                break;
            }
        }
#endif
        if (player.isEmpty()) player = "-";
    }
    if (player == "-") return;
    QProcess::startDetached(player, args + QStringList{path});
#endif
}

} // namespace Sound
