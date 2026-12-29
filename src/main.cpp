#include "app.h"
#include "system/android.h"
#include "system/crash.h"
#include "system/log.h"
#include "ui/canvas.h"
#include "ui/machine.h"
#include "ui/window.h"
#include "ui/words.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QLocale>
#include <QSurfaceFormat>
#include <QTimer>
#include <clocale>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    if (const auto code = runHelperRole(argc, argv))
        return *code;

    setIdentity();
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setRedBufferSize(8);
    format.setGreenBufferSize(8);
    format.setBlueBufferSize(8);
    format.setStencilBufferSize(8); // the painter cuts shapes out with it
    QSurfaceFormat::setDefaultFormat(format);
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C"); // libmpv insists
    QGuiApplication::setQuitOnLastWindowClosed(false);

    const QString home = homeFolder();
    openLog(home);
    logLine(u"start %1, Qt %2, %3"_s.arg(QCoreApplication::applicationVersion(), QLatin1String(qVersion()), QSysInfo::prettyProductName()));
    const int crashes = crashesBefore(home);
    if (crashes)
        logLine(u"the jukebox went down last time, crash number %1"_s.arg(crashes));
    QTimer::singleShot(60 * 60 * 1000, &app, [home] { forgiveCrashes(home); });
    android::start();

    // If the last start died before the first picture appeared, the graphics driver is the
    // usual suspect. Start without it this time.
    const QString starting = home + u"/starting"_s;
    const bool safe = crashes && QFile::exists(starting);
    if (safe)
        logLine(u"the last start failed, painting without the graphics card"_s);
    if (QFile f(starting); f.open(QIODevice::WriteOnly))
        f.close();

    Layout::touch = true;
    if (!loadFonts())
        logLine(u"some fonts are missing"_s);
    chooseLanguage(QLocale::system().uiLanguages().value(0, QLocale::system().name()));

    int code = 0;
    {
        Screen screen(safe);
        Machine machine(home, screen.window());
        screen.attach(&machine);
        QObject::connect(&screen, &Screen::firstFrame, &app, [starting] {
            QFile::remove(starting);
            logLine(u"the first picture is on the screen"_s);
        });
        QObject::connect(&screen, &Screen::closed, &app, &QCoreApplication::quit);
        QObject::connect(&machine, &Machine::quitRequested, &app, &QCoreApplication::quit);
        QObject::connect(&machine, &Machine::leaveRequested, &app, [] { android::leave(); });

        // Without permission the folders look empty, so it comes before the choice of a folder.
        bool wantsFolder = false;
        QString startAt;
        QObject::connect(&machine, &Machine::folderDialogRequested, &app, [&](const QString &at) {
            startAt = at;
            wantsFolder = !android::mayReadFiles();
            wantsFolder ? android::askToReadFiles() : android::pickFolder(at);
        });
        android::callbacks().folderPicked = [&machine](const QString &path) { machine.chooseFolder(path); };

        bool readable = android::mayReadFiles();
        QElapsedTimer away;
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, &machine, [&](Qt::ApplicationState state) {
            if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended) {
                machine.setAsleep(true);
                if (!away.isValid())
                    away.start();
                return;
            }
            machine.setAsleep(false);
            if (state != Qt::ApplicationActive)
                return;
            const bool now = android::mayReadFiles();
            if (std::exchange(wantsFolder, false) && now)
                android::pickFolder(startAt);
            if (now != readable || (away.isValid() && away.elapsed() > 60'000))
                machine.lookSoon();
            readable = now;
            away.invalidate();
        });

        // Two crashes in a row: do not put on the same record again.
        machine.begin(crashes == 1);
        if (!machine.settings().root.isEmpty() && !readable)
            android::askToReadFiles(); // taken away since last time
        screen.show();
        code = app.exec();
        android::callbacks().folderPicked = {};
        screen.window()->hide();
    }
    QFile::remove(starting);
    QFile::remove(home + u"/session.json"_s);
    logLine(u"end"_s);
    return code;
}
