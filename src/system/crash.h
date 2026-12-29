#pragma once
#include <QString>

// Android does not let a program start itself again. But if the jukebox crashed, the next start puts
// the needle back where it was. Closing it, or the system closing it, is not a crash.

// Call once, early. Returns the number of crashes in a row before this start.
int crashesBefore(const QString &home);
void forgiveCrashes(const QString &home); // it has been working well for a long time
