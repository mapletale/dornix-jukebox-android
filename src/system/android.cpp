#include "android.h"

#include "log.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

extern "C" {
#include <libavcodec/jni.h>
}

namespace {

constexpr const char *kBridge = "com/dornix/jukebox/Bridge";

QJniObject context() { return QJniObject(QNativeInterface::QAndroidApplication::context()); }

void later(std::function<void()> fn)
{
    if (qApp)
        QMetaObject::invokeMethod(qApp, std::move(fn), Qt::QueuedConnection);
}

void folderPicked(JNIEnv *, jclass, jstring path)
{
    const QString p = QJniObject(path).toString();
    later([p] {
        if (const auto &f = android::callbacks().folderPicked)
            f(p);
    });
}

void mediaKey(JNIEnv *, jclass, jint what)
{
    static const int keys[] = {Qt::Key_MediaTogglePlayPause, Qt::Key_MediaNext, Qt::Key_MediaPrevious, Qt::Key_MediaStop};
    if (what < 0 || what >= int(std::size(keys)))
        return;
    later([what] {
        if (const auto &f = android::callbacks().mediaKey)
            f(keys[what]);
    });
}

void shown(JNIEnv *, jclass, jboolean on)
{
    later([on] {
        if (const auto &f = android::callbacks().shown)
            f(on);
    });
}

void seek(JNIEnv *, jclass, jlong ms)
{
    later([ms] {
        if (const auto &f = android::callbacks().seek)
            f(double(ms) / 1000);
    });
}

} // namespace

namespace android {

Callbacks &callbacks()
{
    static Callbacks c;
    return c;
}

void start()
{
    // mpv finds the sound system of Android through this.
    av_jni_set_java_vm(QJniEnvironment::javaVM(), nullptr);
    QJniEnvironment env;
    const JNINativeMethod methods[] = {
        {"folderPicked", "(Ljava/lang/String;)V", reinterpret_cast<void *>(folderPicked)},
        {"mediaKey", "(I)V", reinterpret_cast<void *>(mediaKey)},
        {"seek", "(J)V", reinterpret_cast<void *>(seek)},
        {"shown", "(Z)V", reinterpret_cast<void *>(shown)},
    };
    if (!env.registerNativeMethods(kBridge, methods, int(std::size(methods))))
        logLine(QStringLiteral("the Java side is missing"));
}

void bindLibrarian(const QString &name, bool on)
{
    QJniObject::callStaticMethod<void>(kBridge, "bindLibrarian", "(Landroid/content/Context;Ljava/lang/String;Z)V",
                                       context().object(), QJniObject::fromString(name).object<jstring>(), jboolean(on));
}

bool mayReadFiles()
{
    return QJniObject::callStaticMethod<jboolean>(kBridge, "mayReadFiles", "(Landroid/content/Context;)Z", context().object());
}

void askToReadFiles() { QJniObject::callStaticMethod<void>(kBridge, "askToReadFiles", "()V"); }

void pickFolder(const QString &at)
{
    QJniObject::callStaticMethod<void>(kBridge, "pickFolder", "(Ljava/lang/String;)V", QJniObject::fromString(at).object<jstring>());
}

void speak(const QString &language)
{
    QJniObject::callStaticMethod<void>(kBridge, "speak", "(Ljava/lang/String;)V", QJniObject::fromString(language).object<jstring>());
}

void leave() { QJniObject::callStaticMethod<void>(kBridge, "leave", "()V"); }

void playback(int state, const Playing &s)
{
    const auto text = [](const QString &t) { return QJniObject::fromString(t); };
    const QJniObject title = text(s.title), artist = text(s.artist), album = text(s.album), cover = text(s.cover);
    QJniObject::callStaticMethod<void>(kBridge, "playback",
                                       "(Landroid/content/Context;ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JJ)V",
                                       context().object(), jint(state), title.object<jstring>(), artist.object<jstring>(), album.object<jstring>(),
                                       cover.object<jstring>(), jlong(s.duration * 1000), jlong(s.position * 1000));
}

} // namespace android
