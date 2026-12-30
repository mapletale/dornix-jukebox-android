package com.dornix.jukebox;

import android.Manifest;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.IBinder;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.util.Log;
import android.widget.Toast;

import java.io.File;
import java.util.HashMap;
import java.util.Locale;

/** What the C++ side (src/system/android.cpp) asks of Android. */
public class Bridge {
    static final String TAG = "DornixJukebox";
    static final String STORAGE = "com.android.externalstorage.documents";

    static native void folderPicked(String path);
    static native void mediaKey(int what); // 0 play or pause, 1 next, 2 previous, 3 stop
    static native void seek(long ms);
    private static native void shown(boolean on);

    static void tellShown(boolean on) {
        try {
            shown(on);
        } catch (UnsatisfiedLinkError e) {
            Log.d(TAG, "the C++ side is still loading"); // it begins as if it were in sight
        }
    }

    private static volatile String language = "en";

    static void speak(String code) {
        language = code;
    }

    /** In the language of the jukebox, whichever the tablet itself speaks. */
    static String text(Context context, int id) {
        final Configuration own = new Configuration(context.getResources().getConfiguration());
        own.setLocale(Locale.forLanguageTag(language));
        return context.createConfigurationContext(own).getString(id);
    }

    private static final HashMap<String, ServiceConnection> librarians = new HashMap<>();

    static synchronized void bindLibrarian(Context context, String name, boolean on) {
        final Context app = context.getApplicationContext();
        final ServiceConnection old = librarians.remove(name);
        if (old != null) {
            try {
                app.unbindService(old);
            } catch (IllegalArgumentException e) {
                Log.w(TAG, "the librarian had already gone", e);
            }
        }
        if (!on)
            return;
        final ServiceConnection fresh = new ServiceConnection() {
            @Override
            public void onServiceConnected(ComponentName n, IBinder b) { }

            @Override
            public void onServiceDisconnected(ComponentName n) { }
        };
        final Class<?> which = name.equals("covers") ? CoversService.class : CatalogueService.class;
        if (!app.bindService(new Intent(app, which), fresh, Context.BIND_AUTO_CREATE))
            Log.w(TAG, "the librarian cannot be started: " + name);
        librarians.put(name, fresh); // even a failed one has to be unbound
    }

    static boolean mayReadFiles(Context context) {
        if (Build.VERSION.SDK_INT >= 30)
            return Environment.isExternalStorageManager();
        return context.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    static void askToReadFiles() {
        final Activity a = JukeboxActivity.current.get();
        if (a == null)
            return;
        a.runOnUiThread(() -> {
            if (Build.VERSION.SDK_INT < 30) {
                a.requestPermissions(new String[] {Manifest.permission.READ_EXTERNAL_STORAGE}, JukeboxActivity.ALLOW_FILES);
                return;
            }
            Toast.makeText(a, text(a, R.string.allow_files), Toast.LENGTH_LONG).show();
            try {
                a.startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + a.getPackageName())));
            } catch (ActivityNotFoundException e) {
                try {
                    a.startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                } catch (ActivityNotFoundException none) {
                    Log.w(TAG, "this system has no page for the permission", none);
                }
            }
        });
    }

    static void pickFolder(String at) {
        final Activity a = JukeboxActivity.current.get();
        if (a == null)
            return;
        a.runOnUiThread(() -> {
            final Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            final String id = documentId(at);
            pick.putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUri(STORAGE, id != null ? id : "primary:Music"));
            try {
                a.startActivityForResult(pick, JukeboxActivity.PICK_FOLDER);
            } catch (ActivityNotFoundException e) {
                // A television, perhaps: there is nothing to choose with, take the usual place.
                folderPicked(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_MUSIC).getPath());
            }
        });
    }

    /** /storage/emulated/0/Music/Rock is primary:Music/Rock, /storage/1234-5678/Rock is 1234-5678:Rock. */
    private static String documentId(String path) {
        final String own = Environment.getExternalStorageDirectory().getPath();
        if (path.startsWith(own + "/"))
            return "primary:" + path.substring(own.length() + 1);
        final String[] parts = path.split("/", 4);
        return parts.length == 4 && parts[1].equals("storage") ? parts[2] + ":" + parts[3] : null;
    }

    static void picked(Activity a, Uri tree) {
        final String path = pathOf(a, tree);
        if (path == null || !new File(path).isDirectory()) {
            Log.w(TAG, "no path for " + tree);
            Toast.makeText(a, text(a, R.string.no_such_folder), Toast.LENGTH_LONG).show();
            return;
        }
        folderPicked(path);
    }

    // The decoders read files, not the documents of Android, so the way back to a path is needed.
    private static String pathOf(Context context, Uri tree) {
        if (!STORAGE.equals(tree.getAuthority()))
            return null; // a cloud
        final String id = DocumentsContract.getTreeDocumentId(tree);
        final int colon = id.indexOf(':');
        if (colon < 0)
            return null;
        final String volume = id.substring(0, colon), rest = id.substring(colon + 1);
        String base = null;
        if (volume.equals("primary")) {
            base = Environment.getExternalStorageDirectory().getPath();
        } else if (volume.equals("home")) {
            base = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS).getPath();
        } else {
            if (Build.VERSION.SDK_INT >= 30)
                for (StorageVolume v : context.getSystemService(StorageManager.class).getStorageVolumes())
                    if (volume.equalsIgnoreCase(v.getUuid()) && v.getDirectory() != null)
                        base = v.getDirectory().getPath();
            if (base == null)
                base = "/storage/" + volume;
        }
        return rest.isEmpty() ? base : base + "/" + rest;
    }

    static void leave() {
        final Activity a = JukeboxActivity.current.get();
        if (a != null)
            a.runOnUiThread(() -> a.moveTaskToBack(true));
    }

    static void playback(Context context, int state, String title, String artist, String album, String cover, long duration, long position) {
        PlaybackService.update(context.getApplicationContext(), new PlaybackService.Song(state, title, artist, album, cover, duration, position));
    }
}
