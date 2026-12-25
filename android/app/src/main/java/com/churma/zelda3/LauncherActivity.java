package com.churma.zelda3;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

public class LauncherActivity extends Activity {
    private static final int REQ_ROM = 1;
    private static final int REQ_IMPORT_SAVE = 2;
    private static final int REQ_EXPORT_SAVE = 3;
    private static final String PREFS = "zelda3";
    private static final String PREF_PRESET = "preset";
    private static final String PREF_VERSION = "version";
    private static final String VERSION = "0.6";

    private File dir;
    private TextView status;
    private Button playButton;
    private Button presetButton;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            super.onCreate(savedInstanceState);
        } catch (Throwable t) {
            showFatal(t);
            return;
        }

        dir = getFilesDir();
        Diag.step(this, "Launcher.onCreate");

        if (!VERSION.equals(prefs().getString(PREF_VERSION, null))) {
            new File(dir, "crash.txt").delete();
            prefs().edit().putString(PREF_VERSION, VERSION).apply();
        }

        File crash = new File(dir, "crash.txt");
        if (crash.exists()) {
            showCrashScreen(crash);
            return;
        }

        try {
            ensureIni();
            Diag.step(this, "Launcher.ini");
            setContentView(buildUi());
            Diag.step(this, "Launcher.ui");
            updateState();
            Diag.step(this, "Launcher.ready");
        } catch (Throwable t) {
            showFatal(t);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (status != null) {
            try {
                updateState();
            } catch (Throwable t) {
                showFatal(t);
            }
        }
    }

    private void ensureIni() {
        File ini = new File(dir, "zelda3.ini");
        if (ini.exists()) return;
        try (InputStream in = getAssets().open("zelda3.ini");
             OutputStream out = new FileOutputStream(ini)) {
            copy(in, out);
            IniEditor.applyPreset(ini, IniEditor.MODERN);
            prefs().edit().putString(PREF_PRESET, IniEditor.MODERN).apply();
        } catch (Exception e) {
            Toast.makeText(this, "Could not create zelda3.ini: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    private View buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.rgb(17, 19, 24));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(24), dp(32), dp(24), dp(32));
        scroll.addView(root, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView title = new TextView(this);
        title.setText("Zelda 3 — Definitive");
        title.setTextColor(Color.WHITE);
        title.setTextSize(27);
        title.setGravity(Gravity.START);
        root.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText("Android port of codercotton/zelda3, v" + VERSION + " — all modern features");
        subtitle.setTextColor(Color.rgb(170, 180, 195));
        subtitle.setTextSize(14);
        subtitle.setPadding(0, dp(4), 0, dp(20));
        root.addView(subtitle);

        status = new TextView(this);
        status.setTextColor(Color.rgb(200, 210, 225));
        status.setTextSize(15);
        status.setPadding(0, 0, 0, dp(18));
        root.addView(status);

        Button romButton = new Button(this);
        romButton.setText("Select ROM…");
        romButton.setOnClickListener(v -> chooseRom());
        root.addView(romButton, buttonParams());

        playButton = new Button(this);
        playButton.setText("Play");
        playButton.setOnClickListener(v -> play());
        root.addView(playButton, buttonParams());

        Button importSaveButton = new Button(this);
        importSaveButton.setText("Import save (sram.dat / .srm)");
        importSaveButton.setOnClickListener(v -> chooseImportSave());
        root.addView(importSaveButton, buttonParams());

        Button exportSaveButton = new Button(this);
        exportSaveButton.setText("Export save");
        exportSaveButton.setOnClickListener(v -> chooseExportSave());
        root.addView(exportSaveButton, buttonParams());

        presetButton = new Button(this);
        presetButton.setOnClickListener(v -> choosePreset());
        root.addView(presetButton, buttonParams());

        Button logsButton = new Button(this);
        logsButton.setText("Logs");
        logsButton.setOnClickListener(v -> showLogs());
        root.addView(logsButton, buttonParams());

        TextView notes = new TextView(this);
        notes.setText("You need your own US copy of the game (zelda3.sfc or .smc). "
                + "This app contains no game data. The first start builds the game data from the ROM "
                + "and can take a few seconds.\n\n"
                + "Touch controls: D-pad and the SNES buttons are on screen. A controller works too. "
                + "Landscape is the way to play.");
        notes.setTextColor(Color.rgb(150, 158, 172));
        notes.setTextSize(13);
        notes.setPadding(0, dp(22), 0, 0);
        root.addView(notes);

        return scroll;
    }

    private LinearLayout.LayoutParams buttonParams() {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(8);
        return params;
    }

    private void updateState() {
        boolean hasRom = new File(dir, "zelda3.sfc").exists();
        boolean hasAssets = new File(dir, "zelda3_assets.dat").exists();
        if (hasAssets) {
            status.setText("Game data ready.");
        } else if (hasRom) {
            status.setText("ROM ready. The first Play builds the game data.");
        } else {
            status.setText("No ROM yet. Select your own US Link to the Past ROM.");
        }
        if (new File(dir, "crash.txt").exists())
            status.append("\nThe app crashed last time; tap Logs to see why.");
        if (playButton != null) playButton.setEnabled(hasAssets || hasRom);
        if (presetButton != null)
            presetButton.setText("Features: " + IniEditor.title(currentPreset()) + " (tap to change)");
    }

    private void chooseRom() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, REQ_ROM);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        if (requestCode == REQ_ROM) {
            copyRom(data.getData());
        } else if (requestCode == REQ_IMPORT_SAVE) {
            importSave(data.getData());
        } else if (requestCode == REQ_EXPORT_SAVE) {
            exportSave(data.getData());
        }
    }

    private void chooseImportSave() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, REQ_IMPORT_SAVE);
    }

    private void chooseExportSave() {
        File save = new File(dir, "saves/sram.dat");
        if (!save.exists()) {
            showError("Export save", "No save yet. Play the game and save once.");
            return;
        }
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/octet-stream");
        intent.putExtra(Intent.EXTRA_TITLE, "sram.dat");
        startActivityForResult(intent, REQ_EXPORT_SAVE);
    }

    private void importSave(Uri uri) {
        status.setText("Importing save…");
        new Thread(() -> {
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IOException("cannot open the file");
                byte[] all = readAll(in);
                int skip = all.length == 8192 ? 0 : all.length == 8192 + 512 ? 512 : -1;
                if (skip < 0)
                    throw new IOException("expected a 8192-byte .srm or sram.dat; this file has "
                            + all.length + " bytes");

                File saves = new File(dir, "saves");
                if (!saves.isDirectory() && !saves.mkdirs())
                    throw new IOException("cannot create the saves folder");

                File dst = new File(saves, "sram.dat");
                if (dst.exists()) {
                    File backup = new File(saves, "sram.dat.before-import");
                    backup.delete();
                    if (!dst.renameTo(backup))
                        throw new IOException("cannot back up the old save");
                }

                File tmp = new File(saves, "sram.import.tmp");
                try (OutputStream out = new FileOutputStream(tmp)) {
                    out.write(all, skip, 8192);
                }
                if (!tmp.renameTo(dst))
                    throw new IOException("cannot save the imported file");

                runOnUiThread(() -> {
                    status.setText("Save imported. Start the game and choose the file.");
                    updateState();
                    Toast.makeText(this, "Save imported.", Toast.LENGTH_LONG).show();
                });
            } catch (Exception e) {
                runOnUiThread(() -> showError("Import failed", e.getMessage()));
            }
        }).start();
    }

    private void exportSave(Uri uri) {
        File save = new File(dir, "saves/sram.dat");
        new Thread(() -> {
            try (InputStream in = new FileInputStream(save);
                 OutputStream out = getContentResolver().openOutputStream(uri)) {
                if (out == null) throw new IOException("cannot open the destination");
                copy(in, out);
                runOnUiThread(() -> Toast.makeText(this, "Save exported.", Toast.LENGTH_LONG).show());
            } catch (Exception e) {
                runOnUiThread(() -> showError("Export failed", e.getMessage()));
            }
        }).start();
    }

    private void copyRom(Uri uri) {
        status.setText("Copying ROM…");
        new Thread(() -> {
            File tmp = new File(dir, "zelda3.sfc.tmp");
            File dst = new File(dir, "zelda3.sfc");
            try (InputStream in = getContentResolver().openInputStream(uri);
                 OutputStream out = new FileOutputStream(tmp)) {
                if (in == null) throw new IOException("cannot open the file");
                long total = copy(in, out);
                if (total == 0) throw new IOException("the file is empty");
                if (dst.exists() && !dst.delete()) throw new IOException("cannot replace the old ROM");
                if (!tmp.renameTo(dst)) throw new IOException("cannot save the ROM");

                String error = RomCheck.check(dst);
                if (error != null) {
                    dst.delete();
                    runOnUiThread(() -> {
                        status.setText("The ROM was not accepted.");
                        showError("ROM problem", error);
                        updateState();
                    });
                    return;
                }

                File assets = new File(dir, "zelda3_assets.dat");
                if (assets.exists()) assets.delete();
                runOnUiThread(() -> {
                    status.setText("ROM saved. Tap Play; the first start builds the game data.");
                    updateState();
                });
            } catch (Exception e) {
                tmp.delete();
                runOnUiThread(() -> {
                    status.setText("Could not copy the ROM: " + e.getMessage());
                    updateState();
                });
            }
        }).start();
    }

    private void play() {
        File assets = new File(dir, "zelda3_assets.dat");
        File rom = new File(dir, "zelda3.sfc");
        if (!assets.exists()) {
            if (!rom.exists()) {
                status.setText("Choose your ROM first.");
                return;
            }
            String error = RomCheck.check(rom);
            if (error != null) {
                showError("ROM problem", error);
                return;
            }
            Toast.makeText(this, "Building game data from the ROM…", Toast.LENGTH_LONG).show();
        }
        startActivity(new Intent(this, GameActivity.class));
    }

    private void choosePreset() {
        final String[] keys = {IniEditor.MODERN, IniEditor.CLASSIC_WIDESCREEN, IniEditor.CLASSIC};
        final String[] items = {"Modern (all features)", "Classic widescreen", "Classic (SNES 4:3)"};
        new AlertDialog.Builder(this)
                .setTitle("Features")
                .setItems(items, (dialog, which) -> applyPreset(keys[which]))
                .show();
    }

    private void applyPreset(String preset) {
        File ini = new File(dir, "zelda3.ini");
        try {
            IniEditor.applyPreset(ini, preset);
            prefs().edit().putString(PREF_PRESET, preset).apply();
            updateState();
            Toast.makeText(this, "Saved. It applies the next time the game starts.", Toast.LENGTH_LONG).show();
        } catch (Exception e) {
            Toast.makeText(this, "Could not save the settings: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    private void showError(String title, String message) {
        new AlertDialog.Builder(this)
                .setTitle(title)
                .setMessage(message)
                .setPositiveButton("Close", null)
                .show();
    }

    private void showLogs() {
        StringBuilder text = new StringBuilder();
        File crash = new File(dir, "crash.txt");
        File last = new File(dir, "last_output.log");
        if (crash.exists())
            text.append("Last crash:\n").append(readTail(crash, 80)).append("\n\n");
        if (last.exists())
            text.append("Last game output:\n").append(readTail(last, 120)).append('\n');
        if (text.length() == 0) text.append("No logs yet.");
        new AlertDialog.Builder(this)
                .setTitle("Logs")
                .setMessage(text.toString())
                .setPositiveButton("Close", null)
                .setNeutralButton("Clear", (dialog, which) -> {
                    crash.delete();
                    last.delete();
                    updateState();
                })
                .show();
    }

    private void showFatal(Throwable throwable) {
        Diag.crash(this, throwable);
        try {
            TextView view = new TextView(this);
            view.setText("Zelda 3 stopped:\n\n" + Diag.stack(throwable)
                    + "\n\nThe same text is in Download/zelda3-crash.txt.");
            view.setTextSize(11);
            view.setTextColor(Color.WHITE);
            view.setBackgroundColor(Color.BLACK);
            view.setPadding(dp(12), dp(12), dp(12), dp(12));
            ScrollView scroll = new ScrollView(this);
            scroll.addView(view);
            setContentView(scroll);
        } catch (Throwable ignored) {
            finish();
        }
    }

    private void showCrashScreen(File crash) {
        try {
            LinearLayout root = new LinearLayout(this);
            root.setOrientation(LinearLayout.VERTICAL);
            root.setPadding(dp(16), dp(24), dp(16), dp(16));
            root.setBackgroundColor(Color.rgb(17, 19, 24));

            TextView title = new TextView(this);
            title.setText("Zelda 3 stopped last time");
            title.setTextColor(Color.WHITE);
            title.setTextSize(22);
            root.addView(title);

            TextView body = new TextView(this);
            body.setText(readTail(crash, 200)
                    + "\nThe same text is in Download/zelda3-crash.txt.");
            body.setTextSize(10);
            body.setTypeface(Typeface.MONOSPACE);
            body.setTextColor(Color.rgb(220, 225, 235));
            body.setPadding(0, dp(12), 0, dp(12));
            root.addView(body);

            Button retry = new Button(this);
            retry.setText("Try again");
            retry.setOnClickListener(v -> {
                crash.delete();
                recreate();
            });
            root.addView(retry, buttonParams());

            Button clear = new Button(this);
            clear.setText("Clear the log");
            clear.setOnClickListener(v -> {
                crash.delete();
                recreate();
            });
            root.addView(clear, buttonParams());

            ScrollView scroll = new ScrollView(this);
            scroll.addView(root);
            setContentView(scroll);
        } catch (Throwable t) {
            showFatal(t);
        }
    }

    private String readTail(File file, int lines) {
        List<String> tail = new ArrayList<>();
        try (BufferedReader reader = new BufferedReader(
                new InputStreamReader(new FileInputStream(file), StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) {
                tail.add(line);
                if (tail.size() > lines) tail.remove(0);
            }
        } catch (IOException e) {
            return "Could not read " + file.getName() + ": " + e.getMessage();
        }
        StringBuilder text = new StringBuilder();
        for (String line : tail) text.append(line).append('\n');
        return text.toString();
    }

    private String currentPreset() {
        return prefs().getString(PREF_PRESET, IniEditor.MODERN);
    }

    private SharedPreferences prefs() {
        return getSharedPreferences(PREFS, MODE_PRIVATE);
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private static byte[] readAll(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        copy(in, out);
        return out.toByteArray();
    }

    private static long copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[64 * 1024];
        long total = 0;
        int read;
        while ((read = in.read(buffer)) > 0) {
            out.write(buffer, 0, read);
            total += read;
        }
        return total;
    }
}
