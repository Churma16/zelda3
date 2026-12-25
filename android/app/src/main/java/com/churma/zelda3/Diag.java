package com.churma.zelda3;

import android.content.ContentResolver;
import android.content.ContentUris;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import android.util.Log;

import java.io.File;
import java.io.FileWriter;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

final class Diag {
    private static final String TAG = "Zelda3";

    private Diag() {
    }

    static void step(Context context, String message) {
        Log.i(TAG, message);
        try {
            File dir = context.getExternalFilesDir(null);
            if (dir == null) dir = context.getFilesDir();
            try (FileWriter writer = new FileWriter(new File(dir, "startup.txt"), true)) {
                writer.write(System.currentTimeMillis() + " " + message + "\n");
            }
        } catch (Throwable ignored) {
        }
    }

    static String stack(Throwable throwable) {
        return Log.getStackTraceString(throwable);
    }

    static void crash(Context context, Throwable throwable) {
        String text = stack(throwable);
        Log.e(TAG, "Crash", throwable);
        try (FileWriter writer = new FileWriter(new File(context.getFilesDir(), "crash.txt"))) {
            writer.write(text);
        } catch (Throwable ignored) {
        }
        saveDownload(context, "zelda3-crash.txt", text);
    }

    static void text(Context context, String name, String text) {
        saveDownload(context, name, text);
    }

    private static void saveDownload(Context context, String name, String text) {
        try {
            if (Build.VERSION.SDK_INT < 29) return;
            ContentResolver resolver = context.getContentResolver();
            Uri collection = MediaStore.Downloads.EXTERNAL_CONTENT_URI;
            try (Cursor cursor = resolver.query(collection,
                    new String[]{MediaStore.Downloads._ID},
                    MediaStore.Downloads.DISPLAY_NAME + "=?",
                    new String[]{name}, null)) {
                if (cursor != null) {
                    while (cursor.moveToNext())
                        resolver.delete(ContentUris.withAppendedId(collection, cursor.getLong(0)), null, null);
                }
            }
            ContentValues values = new ContentValues();
            values.put(MediaStore.Downloads.DISPLAY_NAME, name);
            values.put(MediaStore.Downloads.MIME_TYPE, "text/plain");
            values.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
            Uri uri = resolver.insert(collection, values);
            if (uri != null) {
                try (OutputStream out = resolver.openOutputStream(uri)) {
                    if (out != null) out.write(text.getBytes(StandardCharsets.UTF_8));
                }
            }
        } catch (Throwable ignored) {
        }
    }
}
