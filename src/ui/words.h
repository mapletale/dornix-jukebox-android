#pragma once
#include <QString>

// Every word on the machine, in English or another language of choice.
struct Words {
    QString code, name, language; // "en", "English", and what the switch is called
    QString play, stop, various, unknown, service, folder, noFolder, pick, rescan, sounds, endless, help, helpTouch, looking, left,
        refreshed, records, nothing, nothingHint, gone, goneHint, empty, emptyHint, unreadable, noAudio, volume, rpm33, rpm45, stereo;
};

const Words &words();
void speak(const QString &code); // English, if there is no such language
QString nextLanguage();
