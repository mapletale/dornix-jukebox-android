#pragma once
#include <QString>
#include <functional>

// Everything that only Java can do on Android. The other side is in android/src/com/dornix/jukebox.
namespace android {

struct Callbacks {
    std::function<void(QString)> folderPicked;
    std::function<void(int)> mediaKey;  // a Qt::Key
    std::function<void(double)> seek;   // seconds
    std::function<void(bool)> shown;    // the window came to the front, or went out of sight
};
Callbacks &callbacks(); // called in the thread of the window

void start();           // connects both sides, once, at the very beginning
void bindLibrarian(const QString &name, bool on);
bool mayReadFiles();
void askToReadFiles();  // opens the settings of the system, the answer is seen when the window is active again
void pickFolder(const QString &at);
void speak(const QString &language); // what the notification and the messages say
void leave();           // to the home screen, the program stays
struct Playing {
    QString title, artist, album, cover;
    double duration = 0, position = 0;
};
void playback(int state, const Playing &song); // 0 stopped, 1 paused, 2 playing

} // namespace android
