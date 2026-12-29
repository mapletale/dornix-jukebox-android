#pragma once
#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <memory>

class QLocalSocket;
class QSocketNotifier;

// One librarian in a process of its own, seen from the jukebox. On Android nobody may simply start
// a program: the librarian is a service of this same application there, and the system brings it to
// life. So the two always meet at a socket in the folder of the application, on a computer as well.
class Helper : public QObject
{
    Q_OBJECT
public:
    // name: "catalogue" or "covers"
    Helper(const QString &home, const QString &name, QObject *parent = nullptr);
    ~Helper() override; // does not say ended()

    void write(const QByteArray &data); // kept until the librarian has come
    void kill();

signals:
    void received(const QByteArray &data);
    void ended(); // once, however it happened

private:
    void launch();
    void dismiss();
    void greet();
    void finish();

    QString m_name;
    QByteArray m_path;
    int m_door = -1;
    QSocketNotifier *m_bell = nullptr;
    QLocalSocket *m_line = nullptr;
    QByteArray m_waiting;
    QTimer m_late;
    qint64 m_pid = 0;
    bool m_over = false;
    struct Launched;
    std::unique_ptr<Launched> m_launched;
};
