package com.dornix.jukebox;

import android.content.Intent;
import android.media.AudioManager;
import android.os.Bundle;

import org.qtproject.qt.android.bindings.QtActivity;

import java.lang.ref.WeakReference;

public class JukeboxActivity extends QtActivity {
    static final int PICK_FOLDER = 4501;
    static final int ALLOW_FILES = 4502;
    static WeakReference<JukeboxActivity> current = new WeakReference<>(null);

    @Override
    public void onCreate(Bundle state) {
        current = new WeakReference<>(this);
        super.onCreate(state);
        // The buttons on the side change the music, not the ringing, even before the first note.
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
    }

    @Override
    public void onResume() {
        super.onResume();
        Bridge.tellShown(true);
    }

    @Override
    public void onStop() {
        Bridge.tellShown(false);
        super.onStop();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request == PICK_FOLDER) {
            if (result == RESULT_OK && data != null && data.getData() != null)
                Bridge.picked(this, data.getData());
            return;
        }
        super.onActivityResult(request, result, data);
    }
}
