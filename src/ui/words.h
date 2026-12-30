#pragma once
#include <QString>

// Every word on the machine.
struct Words {
    QString play, stop, various, unknown, service, folder, noFolder, pick, rescan, sounds, endless, help, helpTouch, looking, left,
        refreshed, records, nothing, nothingHint, gone, goneHint, empty, emptyHint, unreadable, noAudio, volume, rpm33, rpm45, stereo;
};

const Words &words();
