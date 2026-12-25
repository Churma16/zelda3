package com.churma.zelda3;

import android.app.Application;

public class ZeldaApp extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        Diag.step(this, "Application.onCreate");
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, throwable) -> {
            Diag.crash(ZeldaApp.this, throwable);
            if (previous != null) previous.uncaughtException(thread, throwable);
        });
    }
}
