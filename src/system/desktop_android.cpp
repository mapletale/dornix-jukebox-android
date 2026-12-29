#include "desktop.h"

#include "android.h"

// The player on the lock screen, the buttons of the headphones, and a service that keeps the music
// going while the window is out of sight. All of it is in PlaybackService.java.

struct Desktop::Private { };

Desktop::Desktop(QObject *parent) : QObject(parent), d(new Private)
{
    android::callbacks().mediaKey = [this](int key) { emit mediaKey(key); };
    android::callbacks().seek = [this](double at) { emit seek(at); };
}

Desktop::~Desktop()
{
    android::callbacks().mediaKey = {};
    android::callbacks().seek = {};
    android::playback(0, {});
}

void Desktop::keepAwake(bool) { } // the service does it

void Desktop::update(State state, const Song &s)
{
    android::playback(state == State::Playing ? 2 : state == State::Paused ? 1 : 0, {s.title, s.artist, s.album, s.cover, s.duration, s.position});
}
