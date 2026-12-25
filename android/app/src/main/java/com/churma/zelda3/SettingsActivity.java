package com.churma.zelda3;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.os.Bundle;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

public class SettingsActivity extends Activity {
    private static final String PREFS = "zelda3";
    private static final String PREF_PRESET = "preset";
    private static final int REQ_REMAP = 200;
    static final String EXTRA_CHANGED = "changed";

    private File ini;
    private TextView status;
    private boolean changed;

    private static final class Setting {
        final String section, key, label;
        final String[] values, labels;

        Setting(String section, String key, String label, String[] values, String[] labels) {
            this.section = section;
            this.key = key;
            this.label = label;
            this.values = values;
            this.labels = labels;
        }

        boolean isToggle() {
            return values.length == 2 && values[0].equals("0") && values[1].equals("1");
        }
    }

    private static Setting toggle(String section, String key, String label) {
        return new Setting(section, key, label, new String[]{"0", "1"}, new String[]{"Off", "On"});
    }

    private static Setting choice(String section, String key, String label, String[] values, String[] labels) {
        return new Setting(section, key, label, values, labels);
    }

    private static final Setting[] CHEATS = {
            toggle("Features", "Invincible", "Invincible (no damage)"),
    };

    private static final Setting[] SCREEN = {
            toggle("Features", "WidescreenCamera", "Widescreen camera"),
            toggle("Features", "WidescreenHud", "HUD in the corners"),
            toggle("Features", "MinimalHud", "Minimal HUD"),
            toggle("Features", "SeamlessOverworld", "Seamless overworld"),
            choice("Features", "ZoomOut", "Zoom out", new String[]{"100", "125", "150", "175", "200"},
                    new String[]{"Off", "125%", "150%", "175%", "200%"}),
            toggle("Features", "SelectZoom", "Zoom with Select + L/R"),
            toggle("Features", "WideTitleScreen", "Wide title screen"),
    };

    private static final Setting[] PLAY = {
            toggle("Features", "ItemBar", "Item bar (hold R)"),
            toggle("Features", "ModernMenu", "Modern menus"),
            toggle("Features", "LockOn", "Lock-on"),
            choice("Features", "LockOnToggle", "Targeting type", new String[]{"0", "1"}, new String[]{"Hold", "Toggle"}),
            toggle("Features", "Jump", "Jump"),
            toggle("Features", "JumpAttack", "Jump attack"),
            toggle("Features", "Horse", "The horse Rhiannon"),
            toggle("Features", "ControllerVibration", "Controller vibration"),
    };

    private static final Setting[] MAPS = {
            toggle("Features", "DetailedMap", "Detailed maps"),
            toggle("Features", "MapAllSecrets", "Show all secrets on the map"),
            toggle("Features", "FastTravel", "Fast travel from the map"),
            toggle("Features", "DarkWorldBird", "The bird in the Dark World"),
            toggle("Features", "SecretDetector", "Secret detector gem"),
    };

    private static final Setting[] QOL = {
            toggle("Features", "ItemSwitchLR", "Switch items with L and R"),
            toggle("Features", "ItemSwitchLRLimit", "Cycle only the first 4 items"),
            toggle("Features", "ShowMaxItemsInYellow", "Show full counts in yellow"),
            toggle("Features", "MoreActiveBombs", "Four bombs at once"),
            toggle("Features", "CarryMoreRupees", "Carry 9999 rupees"),
            toggle("Features", "TurnWhileDashing", "Turn while dashing"),
            toggle("Features", "MirrorToDarkworld", "Mirror warps to the Dark World"),
            toggle("Features", "CancelBirdTravel", "Cancel bird travel with X"),
            toggle("Features", "CollectItemsWithSword", "Collect items with the sword"),
            toggle("Features", "BreakPotsWithSword", "Break pots with the sword"),
            toggle("Features", "DisableLowHealthBeep", "No low health beep"),
            toggle("Features", "SkipIntroOnKeypress", "Skip the intro with a key press"),
            toggle("Features", "MiscBugFixes", "Fix minor bugs"),
            toggle("Features", "GameChangingBugFixes", "Fix bugs that change gameplay"),
            toggle("General", "Autosave", "Autosave"),
    };

    private static final Setting[] CONTROLS = {
            choice("GamepadMap", "Controls", "Controller layout",
                    new String[]{IniEditor.LAYOUT_DEFAULT, IniEditor.LAYOUT_XBOX_ACTION,
                            IniEditor.LAYOUT_XBOX_LABELS},
                    new String[]{
                            "Default (positional)",
                            "Xbox action (X attack, Y item, A dash, B map/back)",
                            "Xbox labels (A confirm, B back, X map)"
                    }),
            toggle("General", "ContextualBack", "B = back in menus (Xbox action)"),
    };

    private static final Setting[] COMPANION = {
            choice("Features", "CompanionApi", "Companion API", new String[]{"0", "48151"},
                    new String[]{"Off", "On, port 48151"}),
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (savedInstanceState != null)
            changed = savedInstanceState.getBoolean(EXTRA_CHANGED, false);
        ini = new File(getFilesDir(), "zelda3.ini");
        setContentView(buildUi());
    }

    private ScrollView buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.rgb(17, 19, 24));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(20), dp(24), dp(20), dp(32));
        scroll.addView(root, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView title = new TextView(this);
        title.setText("Settings");
        title.setTextColor(Color.WHITE);
        title.setTextSize(26);
        root.addView(title);

        TextView note = new TextView(this);
        note.setText("Changes are saved to zelda3.ini. In the game, the Settings screen restarts "
                + "the game and keeps your progress; from the launcher they apply next time you play. "
                + "The game menu has one-shot cheats and save states.");
        note.setTextColor(Color.rgb(170, 180, 195));
        note.setTextSize(13);
        note.setPadding(0, dp(4), 0, dp(12));
        root.addView(note);

        addPresetRow(root, "Modern", IniEditor.MODERN);
        addPresetRow(root, "Classic widescreen", IniEditor.CLASSIC_WIDESCREEN);
        addPresetRow(root, "Classic (SNES 4:3)", IniEditor.CLASSIC);

        status = new TextView(this);
        status.setTextColor(Color.rgb(120, 200, 140));
        status.setTextSize(13);
        status.setPadding(0, dp(8), 0, dp(8));
        root.addView(status);

        addGroup(root, "Cheats", CHEATS);
        addGroup(root, "Screen", SCREEN);
        addGroup(root, "Play", PLAY);
        addGroup(root, "Maps and secrets", MAPS);
        addGroup(root, "Quality of life", QOL);
        addGroup(root, "Companion app", COMPANION);
        addGroup(root, "Controls", CONTROLS);
        addRemapButton(root);
        addAndroidGroup(root);

        return scroll;
    }

    private void addPresetRow(LinearLayout root, String label, final String preset) {
        Button button = new Button(this);
        button.setText(label);
        button.setOnClickListener(v -> {
            try {
                IniEditor.applyPreset(ini, preset);
                prefs().edit().putString(PREF_PRESET, preset).apply();
                changed = true;
                Toast.makeText(this, "Preset saved. Restart the game to apply.", Toast.LENGTH_LONG).show();
                recreate();
            } catch (Exception e) {
                Toast.makeText(this, "Could not save: " + e.getMessage(), Toast.LENGTH_LONG).show();
            }
        });
        root.addView(button, buttonParams());
    }

    private void addRemapButton(LinearLayout root) {
        Button button = new Button(this);
        button.setText("Per-button controller mapping…");
        button.setOnClickListener(v -> startActivityForResult(
                new Intent(this, RemapActivity.class), REQ_REMAP));
        root.addView(button, buttonParams());
    }

    private void addAndroidGroup(LinearLayout root) {
        TextView header = new TextView(this);
        header.setText("Android");
        header.setTextColor(Color.rgb(232, 184, 74));
        header.setTextSize(15);
        header.setPadding(0, dp(18), 0, dp(6));
        root.addView(header);

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(4), 0, dp(4));

        TextView label = new TextView(this);
        label.setText("Hide touch controls with a controller");
        label.setTextColor(Color.WHITE);
        label.setTextSize(15);
        label.setLayoutParams(new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(label);

        Switch toggle = new Switch(this);
        toggle.setChecked(prefs().getBoolean("hideTouchWithController", true));
        toggle.setOnCheckedChangeListener((buttonView, isChecked) -> {
            prefs().edit().putBoolean("hideTouchWithController", isChecked).apply();
            changed = true;
            status.setText("Saved. Applies the next time the game starts.");
        });
        row.addView(toggle);
        root.addView(row);
    }

    private void addGroup(LinearLayout root, String name, Setting[] settings) {
        TextView header = new TextView(this);
        header.setText(name);
        header.setTextColor(Color.rgb(232, 184, 74));
        header.setTextSize(15);
        header.setPadding(0, dp(18), 0, dp(6));
        root.addView(header);
        for (Setting setting : settings)
            root.addView(buildRow(setting));
    }

    private LinearLayout buildRow(Setting setting) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(4), 0, dp(4));

        TextView label = new TextView(this);
        label.setText(setting.label);
        label.setTextColor(Color.WHITE);
        label.setTextSize(15);
        label.setLayoutParams(new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(label);

        String value = IniEditor.getValue(ini, setting.section, setting.key,
                setting.values[0]);

        if (setting.isToggle()) {
            Switch toggle = new Switch(this);
            toggle.setChecked(value.equals("1") || value.equalsIgnoreCase("true"));
            toggle.setOnCheckedChangeListener((buttonView, isChecked) ->
                    write(setting, isChecked ? "1" : "0"));
            row.addView(toggle);
        } else {
            Button pick = new Button(this);
            pick.setText(labelFor(setting, value));
            pick.setOnClickListener(v -> new AlertDialog.Builder(this)
                    .setTitle(setting.label)
                    .setItems(setting.labels, (dialog, which) -> {
                        write(setting, setting.values[which]);
                        pick.setText(setting.labels[which]);
                        if ("Controls".equals(setting.key)) recreate();
                    })
                    .show());
            row.addView(pick);
        }
        return row;
    }

    private String labelFor(Setting setting, String value) {
        for (int i = 0; i < setting.values.length; i++)
            if (setting.values[i].replace(" ", "").equals(value.replace(" ", "")))
                return setting.labels[i];
        if ("GamepadMap".equals(setting.section) && "Controls".equals(setting.key))
            return "Custom (per-button mapping)";
        return setting.labels[0];
    }

    private void write(Setting setting, String value) {
        try {
            IniEditor.setValue(ini, setting.section, setting.key, value);
            if ("GamepadMap".equals(setting.section) && "Controls".equals(setting.key)) {
                IniEditor.setValue(ini, "General", "ContextualBack",
                        IniEditor.LAYOUT_XBOX_ACTION.equals(value) ? "1" : "0");
            }
            prefs().edit().putString(PREF_PRESET, IniEditor.CUSTOM).apply();
            changed = true;
            status.setText("Saved. Restart the game to apply.");
        } catch (Exception e) {
            status.setText("Could not save: " + e.getMessage());
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_REMAP && resultCode == RESULT_OK) {
            changed = true;
            recreate();
        }
    }

    @Override
    protected void onSaveInstanceState(Bundle outState) {
        super.onSaveInstanceState(outState);
        outState.putBoolean(EXTRA_CHANGED, changed);
    }

    @Override
    public void finish() {
        if (changed)
            setResult(RESULT_OK, new Intent().putExtra(EXTRA_CHANGED, true));
        super.finish();
    }

    private SharedPreferences prefs() {
        return getSharedPreferences(PREFS, MODE_PRIVATE);
    }

    private LinearLayout.LayoutParams buttonParams() {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(6);
        return params;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }
}
