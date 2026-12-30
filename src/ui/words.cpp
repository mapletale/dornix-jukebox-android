#include "words.h"

using namespace Qt::StringLiterals;

namespace {

const Words english{
    .play = u"Play"_s, .stop = u"Stop"_s, .various = u"Various artists"_s, .unknown = u"Untitled"_s,
    .service = u"Service door"_s, .folder = u"Music folder"_s, .noFolder = u"not chosen yet"_s, .pick = u"Choose folder"_s, .rescan = u"Refresh shelf"_s,
    .sounds = u"Mechanical sounds"_s, .endless = u"Put on the next record"_s,
    .help = u"Flip through records: wheel, arrows, or type a name. Drop the needle: click a groove. Pause: space. Volume:\u00a0↑\u00a0↓. Settings: the lock at the bottom right. Quit: %1."_s,
    .helpTouch = u"Flip through records: swipe the shelf or the scale with the letters. Drop the needle: touch a groove or a song. Pause: touch the middle of the record. Another song: swipe the record sideways. Volume: the buttons of your tablet."_s,
    .looking = u"Looking for records"_s, .left = u"Files left: %1"_s, .refreshed = u"The shelf is up to date"_s, .records = u"Records: %1"_s,
    .nothing = u"No music in this folder"_s, .nothingHint = u"Choose another one behind the service door"_s,
    .gone = u"The music folder is out of reach"_s, .goneHint = u"Connect the drive and the records will return"_s,
    .empty = u"The shelf is empty"_s, .emptyHint = u"Choose a music folder"_s,
    .unreadable = u"This record cannot be read"_s, .noAudio = u"No sound device"_s, .volume = u"Volume"_s,
    .rpm33 = u"33⅓ RPM"_s, .rpm45 = u"45 RPM"_s, .stereo = u"stereo"_s,
};

} // namespace

const Words &words() { return english; }
