#include "helper.h"

#include "../system/log.h"

#include <QCoreApplication>
#include <QFile>
#include <QLocalSocket>
#include <QSocketNotifier>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#ifdef Q_OS_ANDROID
#include "../system/android.h"
#else
#include <QProcess>
#endif

namespace {
constexpr int kLateMs = 40'000; // a slow telephone needs a while to load the libraries
}

#ifdef Q_OS_ANDROID

struct Helper::Launched { };
void Helper::launch() { android::bindLibrarian(m_name, true); }
void Helper::dismiss() { android::bindLibrarian(m_name, false); }

#else

struct Helper::Launched { QProcess process; };

void Helper::launch()
{
    QProcess &p = m_launched->process;
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    connect(&p, &QProcess::finished, this, &Helper::finish);
    connect(&p, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finish();
    });
    p.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--librarian"), QFile::decodeName(m_path)});
}

void Helper::dismiss()
{
    m_launched->process.disconnect(this);
    m_launched->process.kill();
    m_launched->process.waitForFinished(500);
}

#endif

Helper::Helper(const QString &home, const QString &name, QObject *parent)
    : QObject(parent), m_name(name), m_path(QFile::encodeName(home + u'/' + name + QStringLiteral(".sock"))), m_launched(new Launched)
{
    m_late.setSingleShot(true);
    connect(&m_late, &QTimer::timeout, this, [this] {
        logLine(QStringLiteral("the librarian for %1 did not come").arg(m_name));
        finish();
    });
    m_late.start(kLateMs);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    m_door = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    ::unlink(m_path.constData());
    if (m_door < 0 || size_t(m_path.size()) >= sizeof address.sun_path) {
        logLine(QStringLiteral("no socket for the librarian"));
        QMetaObject::invokeMethod(this, &Helper::finish, Qt::QueuedConnection);
        return;
    }
    std::memcpy(address.sun_path, m_path.constData(), size_t(m_path.size()));
    if (::bind(m_door, reinterpret_cast<const sockaddr *>(&address), sizeof address) != 0 || ::listen(m_door, 1) != 0) {
        logLine(QStringLiteral("no socket for the librarian: %1").arg(QString::fromLocal8Bit(std::strerror(errno))));
        QMetaObject::invokeMethod(this, &Helper::finish, Qt::QueuedConnection);
        return;
    }
    m_bell = new QSocketNotifier(m_door, QSocketNotifier::Read, this);
    connect(m_bell, &QSocketNotifier::activated, this, &Helper::greet);
    launch();
}

Helper::~Helper()
{
    m_over = true;
    if (m_line)
        m_line->disconnect(this);
    kill(); // it only reads, and its cache file is written atomically
    dismiss();
    delete m_bell;
    if (m_door >= 0)
        ::close(m_door);
}

void Helper::greet()
{
    const int fd = ::accept4(m_door, nullptr, nullptr, SOCK_CLOEXEC);
    if (fd < 0)
        return;
    ucred who{};
    socklen_t size = sizeof who;
    if (m_line || ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &who, &size) != 0 || who.uid != ::getuid()) {
        ::close(fd);
        return;
    }
    m_pid = who.pid;
    m_late.stop();
    m_line = new QLocalSocket(this);
    connect(m_line, &QLocalSocket::readyRead, this, [this] { emit received(m_line->readAll()); });
    connect(m_line, &QLocalSocket::disconnected, this, &Helper::finish, Qt::QueuedConnection);
    m_line->setSocketDescriptor(fd);
    m_line->write(std::exchange(m_waiting, {}));
}

void Helper::write(const QByteArray &data)
{
    if (m_line)
        m_line->write(data);
    else
        m_waiting += data;
}

void Helper::kill()
{
    if (m_pid > 0)
        ::kill(pid_t(std::exchange(m_pid, 0)), SIGKILL);
    else if (!m_over && !m_line)
        QMetaObject::invokeMethod(this, &Helper::finish, Qt::QueuedConnection);
}

void Helper::finish()
{
    if (std::exchange(m_over, true))
        return;
    m_late.stop();
    m_pid = 0; // the number may soon belong to somebody else
    emit ended();
}
