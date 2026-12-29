#pragma once
#include <QString>
#include <memory>

// How loud the music is at a given moment, for the lights of the jukebox. libmpv for Android comes
// without the filter that measures it, so a thread of its own decodes the song once more, always a
// few seconds ahead of the needle, and writes down the peaks. Never makes anybody wait.
class Meter
{
public:
    Meter();
    ~Meter();
    // Loudness 0..1 at a second of the file, 0 while it is not known yet. Asking is also what keeps
    // the thread going: when nobody asks, it rests.
    double at(const QString &path, double second);

private:
    struct Private;
    std::shared_ptr<Private> d; // shared with the thread, which may hang in a dead drive longer than we live
};
