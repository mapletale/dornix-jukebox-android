#pragma once
#include <QObject>
#include <memory>

// What the desktop has to know about a running record: do not fall asleep, and where to send
// the media keys (on Linux they come through MPRIS, elsewhere straight to the window).
class Desktop : public QObject
{
    Q_OBJECT
public:
    explicit Desktop(QObject *parent = nullptr);
    ~Desktop() override;

    enum class State { Stopped, Paused, Playing };
    // Seconds and the picture are for the player of the lock screen.
    struct Song {
        QString title, artist, album, cover;
        double duration = 0, position = 0;
    };
    void update(State state, const Song &song);
    void update(State state) { update(state, Song()); }

signals:
    void mediaKey(int qtKey);
    void raise();
    void seek(double position);

private:
    void keepAwake(bool on);
    struct Private;
    std::unique_ptr<Private> d;
};
