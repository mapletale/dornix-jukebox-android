#include "crash.h"

#include <QFile>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

namespace {

constexpr int kSignals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
char markPath[1024];
struct sigaction before[NSIG];

QString countPath(const QString &home) { return home + QStringLiteral("/crashes"); }

// Only creates an empty file, that is allowed even in a dying process. Then whoever was there before
// us takes over: on Android it writes the report for the system log.
void onCrash(int sig, siginfo_t *info, void *)
{
    const int fd = ::open(markPath, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    if (fd >= 0)
        ::close(fd);
    ::sigaction(sig, &before[sig], nullptr);
    if (!info || info->si_code <= 0) // sent by somebody: it will not happen again by itself
        ::raise(sig);
}

} // namespace

int crashesBefore(const QString &home)
{
    const QString mark = home + QStringLiteral("/crashed");
    int count = 0;
    if (QFile::remove(mark)) {
        if (QFile f(countPath(home)); f.open(QIODevice::ReadOnly))
            count = f.readAll().toInt();
        ++count;
        if (QFile f(countPath(home)); f.open(QIODevice::WriteOnly))
            f.write(QByteArray::number(count));
    } else {
        forgiveCrashes(home);
    }
    qstrncpy(markPath, QFile::encodeName(mark).constData(), sizeof markPath);
    // A separate stack, so that even a stack overflow is noticed.
    static char stack[64 * 1024];
    stack_t alt{};
    alt.ss_sp = stack;
    alt.ss_size = sizeof stack;
    if (stack_t old{}; ::sigaltstack(nullptr, &old) == 0 && (old.ss_flags & SS_DISABLE)) // Android has already made one
        ::sigaltstack(&alt, nullptr);
    struct sigaction action{};
    action.sa_sigaction = onCrash;
    action.sa_flags = SA_ONSTACK | SA_SIGINFO;
    for (const int sig : kSignals)
        ::sigaction(sig, &action, &before[sig]);
    return count;
}

void forgiveCrashes(const QString &home) { QFile::remove(countPath(home)); }
