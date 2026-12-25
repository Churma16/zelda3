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
import android.widget.TextView;

import java.io.File;
import java.io.IOException;

public class RemapActivity extends Activity {
    private static final String PREFS = "zelda3";
    private static final String PREF_PRESET = "preset";
    private static final String SECTION = "GamepadMap";
    private static final String KEY = "Controls";
    private static final String EXTRA_CHANGED = "changed";

    private static final String[] SLOT_LABELS = {
            "Up", "Down", "Left", "Right", "Select", "Start",
            "A (confirm / action)", "B (attack / back)", "X (map)", "Y (item)", "L", "R"
    };

    private static final String[] BUTTON_VALUES = {
            "DpadUp", "DpadDown", "DpadLeft", "DpadRight",
            "A", "B", "X", "Y", "Lb", "Rb", "Back", "Start", "L3", "R3", "L2", "R2"
    };

    private static final String[] BUTTON_LABELS = {
            "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right",
            "A (bottom)", "B (right)", "X (left)", "Y (top)",
            "LB", "RB", "Back / View", "Start / Menu",
            "L3 (left stick)", "R3 (right stick)", "LT", "RT"
    };

    private File ini;
    private String[] mapping;
    private Button[] pickButtons;
    private TextView status;
    private boolean changed;
    private boolean loadWasInvalid;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (savedInstanceState != null)
            changed = savedInstanceState.getBoolean(EXTRA_CHANGED, false);
        ini = new File(getFilesDir(), "zelda3.ini");
        mapping = loadMapping();
        pickButtons = new Button[SLOT_LABELS.length];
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
        title.setText("Controller buttons");
        title.setTextColor(Color.WHITE);
        title.setTextSize(26);
        root.addView(title);

        TextView note = new TextView(this);
        note.setText("Pick the physical button for each SNES control. "
                + "The Guide / Mode button opens the in-game menu and is not listed here. "
                + "These values are written to [GamepadMap] Controls in zelda3.ini.");
        note.setTextColor(Color.rgb(170, 180, 195));
        note.setTextSize(13);
        note.setPadding(0, dp(4), 0, dp(12));
        root.addView(note);

        for (int i = 0; i < SLOT_LABELS.length; i++)
            root.addView(buildRow(i));

        status = new TextView(this);
        status.setTextColor(Color.rgb(120, 200, 140));
        status.setTextSize(13);
        status.setPadding(0, dp(8), 0, dp(8));
        if (loadWasInvalid)
            status.setText("The saved mapping was unknown; showing the positional default.");
        root.addView(status);

        Button reset = new Button(this);
        reset.setText("Reset to positional default");
        reset.setOnClickListener(v -> {
            mapping = parse(IniEditor.LAYOUT_DEFAULT);
            updateLabels();
            save("Default mapping saved.");
        });
        root.addView(reset, buttonParams());

        Button done = new Button(this);
        done.setText("Done");
        done.setOnClickListener(v -> finish());
        root.addView(done, buttonParams());

        return scroll;
    }

    private LinearLayout buildRow(final int slot) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(4), 0, dp(4));

        TextView label = new TextView(this);
        label.setText(SLOT_LABELS[slot]);
        label.setTextColor(Color.WHITE);
        label.setTextSize(15);
        label.setLayoutParams(new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(label);

        Button pick = new Button(this);
        pick.setText(labelFor(mapping[slot]));
        pick.setOnClickListener(v -> choose(slot));
        pickButtons[slot] = pick;
        row.addView(pick);
        return row;
    }

    private void choose(final int slot) {
        new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(SLOT_LABELS[slot])
                .setItems(BUTTON_LABELS, (dialog, which) -> {
                    mapping[slot] = BUTTON_VALUES[which];
                    updateLabels();
                    save("Saved. Restart the game to apply.");
                })
                .show();
    }

    private void updateLabels() {
        for (int i = 0; i < mapping.length; i++)
            pickButtons[i].setText(labelFor(mapping[i]));
    }

    private String labelFor(String value) {
        for (int i = 0; i < BUTTON_VALUES.length; i++)
            if (BUTTON_VALUES[i].equals(value))
                return BUTTON_LABELS[i];
        return value;
    }

    private void save(String message) {
        try {
            IniEditor.setGamepadControls(ini, join(mapping));
            prefs().edit().putString(PREF_PRESET, IniEditor.CUSTOM).apply();
            changed = true;
            status.setText(message);
        } catch (IOException e) {
            status.setText("Could not save: " + e.getMessage());
        }
    }

    private String[] loadMapping() {
        String raw = IniEditor.getValue(ini, SECTION, KEY, IniEditor.LAYOUT_DEFAULT);
        String[] parsed = parse(raw);
        if (parsed != null)
            return parsed;
        loadWasInvalid = true;
        return parse(IniEditor.LAYOUT_DEFAULT);
    }

    private String[] parse(String raw) {
        String[] parts = raw.split(",");
        if (parts.length != SLOT_LABELS.length)
            return null;
        String[] result = new String[SLOT_LABELS.length];
        for (int i = 0; i < parts.length; i++) {
            int index = buttonIndex(parts[i].trim());
            if (index < 0)
                return null;
            result[i] = BUTTON_VALUES[index];
        }
        return result;
    }

    private int buttonIndex(String value) {
        for (int i = 0; i < BUTTON_VALUES.length; i++)
            if (BUTTON_VALUES[i].equalsIgnoreCase(value))
                return i;
        if ("L1".equalsIgnoreCase(value))
            return buttonIndex("Lb");
        if ("R1".equalsIgnoreCase(value))
            return buttonIndex("Rb");
        return -1;
    }

    private String join(String[] values) {
        StringBuilder result = new StringBuilder();
        for (int i = 0; i < values.length; i++) {
            if (i > 0)
                result.append(',');
            result.append(values[i]);
        }
        return result.toString();
    }

    @Override
    protected void onSaveInstanceState(Bundle outState) {
        super.onSaveInstanceState(outState);
        outState.putBoolean(EXTRA_CHANGED, changed);
    }

    @Override
    public void finish() {
        if (changed)
            setResult(RESULT_OK, new Intent());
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
