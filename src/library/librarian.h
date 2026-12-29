#pragma once
#include <QByteArray>

// The librarian is this same program started with "--librarian", on Android a service in a process of its own. It walks the media folder,
// reads tags and prepares covers. A broken file can at worst take this process down;
// LibrarianClient restarts it and skips the file.
// It talks through the socket the jukebox waits at, or through stdin and stdout when no socket is given.
int runLibrarian(const QByteArray &socketPath = {});
