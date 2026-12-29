#include "app.h"

#include "library/librarian.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#ifdef Q_OS_ANDROID
#include <QtCore/private/qandroidextras_p.h>
#endif
#include <cstring>
#include <thread>

using namespace Qt::StringLiterals;

void setIdentity()
{
    QCoreApplication::setApplicationName(u"Dornix Jukebox"_s);
    QCoreApplication::setApplicationVersion(QStringLiteral(JUKEBOX_VERSION));
}

QString homeFolder()
{
    QString home = qEnvironmentVariable("JUKEBOX_HOME");
    if (home.isEmpty())
        home = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(home);
    return QDir(home).absolutePath();
}

std::optional<int> runHelperRole(int argc, char **argv)
{
#ifdef Q_OS_ANDROID
    // The manifest gives each librarian a process with a name: com.dornix.jukebox:catalogue.
    QFile f(u"/proc/self/cmdline"_s);
    const QByteArray process = f.open(QIODevice::ReadOnly) ? QByteArray(f.readAll().constData()) : QByteArray();
    const auto colon = process.lastIndexOf(':');
    if (colon < 0)
        return std::nullopt;
    setIdentity();
    // Android wants an answer from every service within twenty seconds, or it takes the process away.
    // Qt holds the answer back until this object exists. The librarian works in a thread beside it.
    QAndroidService app(argc, argv);
    std::thread(runLibrarian, QFile::encodeName(homeFolder() + u'/' + QString::fromLatin1(process.mid(colon + 1)) + u".sock"_s)).detach();
    return app.exec();
#else
    if (argc < 2 || std::strcmp(argv[1], "--librarian") != 0)
        return std::nullopt;
    setIdentity();
    QCoreApplication app(argc, argv);
    return runLibrarian(argc > 2 ? QByteArray(argv[2]) : QByteArray());
#endif
}
