package com.churma.zelda3;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public class LauncherActivity extends Activity {
    private static final int REQ_ROM = 1;
    private static final String PREFS = "zelda3";
    private static final String PREF_PRESET = "preset";

    private File dir;
    private TextView status;
    private Button playButton;
    private Button presetButton;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        dir = getFilesDir();
        ensureIni();
        setContentView(buildUi());
        updateState();
    }

    @Override
    protected void onResume() {
        super.onResume();
        updateState();
    }

    private void ensureIni() {
        File ini = new File(dir, "zelda3.ini");
        if (ini.exists()) return;
        try (InputStream in = getAssets().open("zelda3.ini");
             OutputStream out = new FileOutputStream(ini)) {
            copy(in, out);
            IniEditor.applyPreset(ini, IniEditor.MODERN);
            prefs().edit().putString(PREF_PRESET, IniEditor.MODERN).apply();
        } catch (IOException e) {
            Toast.makeText(this, "Could not create zelda3.ini: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    private LinearLayout buildUi() {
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
        subtitle.setText("Android port of codercotton/zelda3, with all modern features");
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

        presetButton = new Button(this);
        presetButton.setOnClickListener(v -> choosePreset());
        root.addView(presetButton, buttonParams());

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

        return root;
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
        if (requestCode == REQ_ROM && resultCode == RESULT_OK && data != null && data.getData() != null)
            copyRom(data.getData());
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
        if (!new File(dir, "zelda3.sfc").exists() && !new File(dir, "zelda3_assets.dat").exists()) {
            status.setText("Choose your ROM first.");
            return;
        }
        if (!new File(dir, "zelda3_assets.dat").exists())
            Toast.makeText(this, "Building game data from the ROM…", Toast.LENGTH_LONG).show();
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
        } catch (IOException e) {
            Toast.makeText(this, "Could not save the settings: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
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
