package com.dornix.jukebox;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ServiceInfo;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.drawable.Icon;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;

/**
 * The music itself is played by libmpv in the C++ part of the program. This service tells Android
 * about it: the player on the lock screen, the buttons of the headphones, telephone calls, and that
 * the program has to live on while its window is out of sight.
 */
public class PlaybackService extends Service {
    static final int STOPPED = 0, PAUSED = 1, PLAYING = 2;
    private static final int PLAY_PAUSE = 0, NEXT = 1, PREVIOUS = 2, STOP = 3;
    private static final String CHANNEL = "playing", ACTION = "com.dornix.jukebox.KEY", KEY = "key";
    // The next record needs a moment to get to the turntable, and in the background a service that
    // has stopped may not be started again.
    private static final long LINGER_MS = 20_000;

    static class Song {
        final int state;
        final String title, artist, album, cover;
        final long duration, position;

        Song(int state, String title, String artist, String album, String cover, long duration, long position) {
            this.state = state;
            this.title = title;
            this.artist = artist;
            this.album = album;
            this.cover = cover;
            this.duration = duration;
            this.position = position;
        }
    }

    private static final Handler main = new Handler(Looper.getMainLooper());
    private static Song song = new Song(STOPPED, "", "", "", "", 0, 0);
    private static PlaybackService self;

    static void update(Context context, Song now) {
        main.post(() -> {
            song = now;
            if (self != null) {
                self.apply();
            } else if (now.state == PLAYING) {
                try {
                    context.startForegroundService(new Intent(context, PlaybackService.class));
                } catch (RuntimeException e) { // the window is out of sight: the music plays for as long as the system lets it
                    Log.w(Bridge.TAG, "the service cannot be started now", e);
                }
            }
        });
    }

    private MediaSession session;
    private AudioManager audio;
    private AudioFocusRequest focus;
    private PowerManager.WakeLock awake;
    private boolean focused, resume; // resume: silent only because somebody else asked for a moment
    private String coverPath = "";
    private Bitmap cover;
    private final Runnable leave = this::stopSelf;

    // Headphones pulled out: nobody wants to hear the music from the speaker of the phone.
    private final BroadcastReceiver noisy = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            resume = false;
            pause();
        }
    };

    @Override
    public void onCreate() {
        super.onCreate();
        self = this;
        audio = getSystemService(AudioManager.class);
        final AudioAttributes music = new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
        focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN).setAudioAttributes(music)
                .setOnAudioFocusChangeListener(this::focusChanged, main).build();
        awake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "dornix:record");
        awake.setReferenceCounted(false);
        final NotificationChannel channel = new NotificationChannel(CHANNEL, Bridge.text(this, R.string.channel), NotificationManager.IMPORTANCE_LOW);
        channel.setShowBadge(false);
        getSystemService(NotificationManager.class).createNotificationChannel(channel);
        session = new MediaSession(this, "DornixJukebox");
        session.setPlaybackToLocal(music);
        session.setSessionActivity(window());
        session.setCallback(new MediaSession.Callback() {
            @Override
            public void onPlay() {
                if (song.state == PAUSED)
                    Bridge.mediaKey(PLAY_PAUSE);
            }

            @Override
            public void onPause() {
                resume = false;
                pause();
            }

            @Override
            public void onStop() {
                Bridge.mediaKey(STOP);
            }

            @Override
            public void onSkipToNext() {
                Bridge.mediaKey(NEXT);
            }

            @Override
            public void onSkipToPrevious() {
                Bridge.mediaKey(PREVIOUS);
            }

            @Override
            public void onSeekTo(long position) {
                Bridge.seek(position);
            }
        }, main);
        final IntentFilter unplugged = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
        if (Build.VERSION.SDK_INT >= 33)
            registerReceiver(noisy, unplugged, Context.RECEIVER_NOT_EXPORTED);
        else
            registerReceiver(noisy, unplugged);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int id) {
        if (intent != null && ACTION.equals(intent.getAction())) {
            resume = false;
            Bridge.mediaKey(intent.getIntExtra(KEY, PLAY_PAUSE));
        }
        apply();
        return START_NOT_STICKY; // without the jukebox there is nothing to play
    }

    @Override
    public void onDestroy() {
        main.removeCallbacks(leave);
        self = null;
        unregisterReceiver(noisy);
        audio.abandonAudioFocusRequest(focus);
        awake.release();
        session.release();
        super.onDestroy();
    }

    @Override
    public void onTaskRemoved(Intent root) { // swiped away: that is how a program is closed on a phone
        Bridge.mediaKey(STOP);
        stopSelf();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    private void pause() {
        if (song.state == PLAYING)
            Bridge.mediaKey(PLAY_PAUSE);
    }

    private void focusChanged(int change) {
        if (change == AudioManager.AUDIOFOCUS_GAIN) {
            focused = true;
            if (resume && song.state == PAUSED)
                Bridge.mediaKey(PLAY_PAUSE);
            resume = false;
        } else if (change == AudioManager.AUDIOFOCUS_LOSS) {
            focused = resume = false;
            pause();
        } else if (change == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT) {
            resume = song.state == PLAYING;
            pause();
        } // for a short announcement the system itself makes the music quieter
    }

    private void apply() {
        final Song now = song;
        main.removeCallbacks(leave);
        if (now.state == PLAYING) {
            resume = false;
            awake.acquire();
            if (!focused)
                focused = audio.requestAudioFocus(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
            if (!focused)
                pause(); // a telephone call
        } else if (now.state == PAUSED) {
            awake.release();
        } else {
            resume = false;
            awake.acquire(LINGER_MS);
            main.postDelayed(leave, LINGER_MS);
        }
        final long can = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP
                | PlaybackState.ACTION_SKIP_TO_NEXT | PlaybackState.ACTION_SKIP_TO_PREVIOUS | PlaybackState.ACTION_SEEK_TO;
        session.setPlaybackState(new PlaybackState.Builder().setActions(now.state == STOPPED ? 0 : can)
                .setState(now.state == PLAYING ? PlaybackState.STATE_PLAYING : now.state == PAUSED ? PlaybackState.STATE_PAUSED : PlaybackState.STATE_STOPPED,
                        now.position, now.state == PLAYING ? 1 : 0).build());
        if (now.state != STOPPED)
            describe(now);
        session.setActive(now.state != STOPPED);
        try {
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(1, notification(now), ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
            else
                startForeground(1, notification(now));
        } catch (RuntimeException e) {
            Log.w(Bridge.TAG, "not in the foreground", e);
        }
    }

    private void describe(Song now) {
        if (!now.cover.equals(coverPath)) {
            coverPath = now.cover;
            final BitmapFactory.Options half = new BitmapFactory.Options();
            half.inSampleSize = 2;
            cover = coverPath.isEmpty() ? null : BitmapFactory.decodeFile(coverPath, half);
        }
        final MediaMetadata.Builder m = new MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, now.title)
                .putString(MediaMetadata.METADATA_KEY_ARTIST, now.artist).putString(MediaMetadata.METADATA_KEY_ALBUM, now.album)
                .putLong(MediaMetadata.METADATA_KEY_DURATION, now.duration);
        if (cover != null)
            m.putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, cover);
        session.setMetadata(m.build());
    }

    private PendingIntent window() {
        return PendingIntent.getActivity(this, 0, new Intent(this, JukeboxActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE);
    }

    private Notification.Action button(int key, int icon, int name) {
        final Intent press = new Intent(this, PlaybackService.class).setAction(ACTION).putExtra(KEY, key);
        return new Notification.Action.Builder(Icon.createWithResource(this, icon), Bridge.text(this, name),
                PendingIntent.getService(this, key + 1, press, PendingIntent.FLAG_IMMUTABLE)).build();
    }

    private Notification notification(Song now) {
        final Notification.Builder b = new Notification.Builder(this, CHANNEL).setSmallIcon(R.drawable.ic_record).setContentIntent(window())
                .setVisibility(Notification.VISIBILITY_PUBLIC).setShowWhen(false).setOngoing(now.state == PLAYING);
        if (now.state == STOPPED)
            return b.setContentTitle(Bridge.text(this, R.string.app_name)).build();
        final boolean playing = now.state == PLAYING;
        return b.setContentTitle(now.title).setContentText(now.artist).setSubText(now.album).setLargeIcon(cover)
                .addAction(button(PREVIOUS, R.drawable.ic_previous, R.string.previous))
                .addAction(button(PLAY_PAUSE, playing ? R.drawable.ic_pause : R.drawable.ic_play, playing ? R.string.pause : R.string.play))
                .addAction(button(NEXT, R.drawable.ic_next, R.string.next))
                .setStyle(new Notification.MediaStyle().setMediaSession(session.getSessionToken()).setShowActionsInCompactView(0, 1, 2)).build();
    }
}
