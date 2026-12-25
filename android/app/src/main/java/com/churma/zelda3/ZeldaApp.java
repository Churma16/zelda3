package com.churma.zelda3;

import android.app.Application;
import android.util.Log;

import java.io.File;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.util.Date;

public class ZeldaApp extends Application {
    private static final String TAG = "Zelda3";

    @Override
    public void onCreate() {
        super.onCreate();
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, throwable) -> {
            try (PrintWriter writer = new PrintWriter(new File(getFilesDir(), "crash.txt"))) {
                writer.println(new Date().toString());
                writer.println("Thread: " + thread.getName());
                throwable.printStackTrace(writer);
            } catch (Throwable t) {
                Log.e(TAG, "Could not write crash.txt", t);
            }
            Log.e(TAG, "Uncaught exception", throwable);
            if (previous != null) previous.uncaughtException(thread, throwable);
        });
    }
}
