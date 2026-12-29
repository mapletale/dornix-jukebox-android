package com.dornix.jukebox;

import android.content.Intent;
import android.os.Binder;
import android.os.IBinder;

import org.qtproject.qt.android.bindings.QtService;

/**
 * The librarian who reads the tags. It starts the same C++ program in a process of its own (see
 * runHelperRole() in app.cpp), so that a damaged file can only bring down the librarian.
 */
public class CatalogueService extends QtService {
    // They talk through a socket. The connection only keeps the process alive.
    @Override
    public IBinder onBind(Intent intent) {
        return new Binder();
    }
}
