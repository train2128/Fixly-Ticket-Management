#ifndef FIXLY_SOUND_H
#define FIXLY_SOUND_H

// A short, soft two-note chime for new notifications. Generated once into a
// small WAV file and played with the system's own player (no extra Qt module):
// PlaySound on Windows, pw-play / paplay / aplay on Linux, afplay on macOS.
namespace Sound {
void notify(bool force = false);   // respects the per-computer setting unless forced
}

#endif
