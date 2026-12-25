package com.churma.zelda3;

import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;

import java.io.File;

public class GameActivity extends SDLActivity {
    private TouchControlsView touchControls;
    private boolean invincible;
    private boolean menuOpen;
    private InputManager inputManager;
    private boolean controllerConnected;
    private boolean hideTouchWithController;

    private final InputManager.InputDeviceListener inputDeviceListener = new InputManager.InputDeviceListener() {
        @Override
        public void onInputDeviceAdded(int deviceId) {
            updateControllerState(true);
        }

        @Override
        public void onInputDeviceRemoved(int deviceId) {
            updateControllerState(true);
        }

        @Override
        public void onInputDeviceChanged(int deviceId) {
            updateControllerState(true);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            super.onCreate(savedInstanceState);
        } catch (Throwable t) {
            Diag.crash(this, t);
            showFatal(t);
            return;
        }

        Diag.step(this, "Game.onCreate");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        inputManager = (InputManager) getSystemService(INPUT_SERVICE);
        hideTouchWithController = getSharedPreferences("zelda3", MODE_PRIVATE)
                .getBoolean("hideTouchWithController", true);

        try {
            invincible = "1".equals(IniEditor.getValue(
                    new File(getFilesDir(), "zelda3.ini"), "Features", "Invincible", "0"));
            touchControls = new TouchControlsView(this);
            touchControls.setMenuListener(this::showGameMenu);
            mLayout.addView(touchControls, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            hideSystemUi();
            Diag.step(this, "Game.ready");
        } catch (Throwable t) {
            Diag.crash(this, t);
            showFatal(t);
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{"SDL2", "main"};
    }

    @Override
    protected String[] getArguments() {
        String dir = getFilesDir().getAbsolutePath();
        Diag.step(this, "Game.arguments " + dir);
        return new String[]{dir};
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (inputManager != null) {
            inputManager.registerInputDeviceListener(inputDeviceListener, null);
            updateControllerState(true);
        }
    }

    @Override
    protected void onPause() {
        if (inputManager != null) inputManager.unregisterInputDeviceListener(inputDeviceListener);
        if (touchControls != null) touchControls.releaseAll();
        super.onPause();
    }

    private void updateControllerState(boolean notify) {
        boolean connected = false;
        if (inputManager != null) {
            for (int id : inputManager.getInputDeviceIds()) {
                InputDevice device = inputManager.getInputDevice(id);
                if (device == null) continue;
                int sources = device.getSources();
                if ((sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                        || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) {
                    connected = true;
                    break;
                }
            }
        }
        if (connected == controllerConnected) return;
        controllerConnected = connected;
        if (touchControls != null)
            touchControls.setControlsHidden(hideTouchWithController && connected);
        if (notify && hideTouchWithController)
            toast(connected ? "Controller connected — touch controls hidden"
                    : "Controller disconnected — touch controls shown");
    }

    @Override
    public void onBackPressed() {
        finish();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing() && !isChangingConfigurations()) {
            // The game keeps its state in C globals. A fresh process is the safe way to start again.
            System.exit(0);
        }
    }

    private void showGameMenu() {
        if (menuOpen || isFinishing()) return;
        menuOpen = true;
        nativeSetPaused(true);

        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setPadding(dp(20), dp(8), dp(20), dp(8));
        layout.addView(menuButton("Save state", () -> showStateSlots(true)));
        layout.addView(menuButton("Load state", () -> showStateSlots(false)));
        layout.addView(menuButton("Cheats", this::showCheats));

        dialog()
                .setTitle("Game menu")
                .setView(layout)
                .setNegativeButton("Resume", null)
                .setOnDismissListener(d -> {
                    menuOpen = false;
                    nativeSetPaused(false);
                })
                .show();
    }

    private Button menuButton(String label, Runnable action) {
        Button button = new Button(this);
        button.setText(label);
        button.setOnClickListener(v -> action.run());
        return button;
    }

    private void showStateSlots(boolean save) {
        String[] items = new String[4];
        for (int i = 0; i < items.length; i++)
            items[i] = "Slot " + (i + 1) + (save || stateFile(i).exists() ? "" : " (empty)");

        dialog()
                .setTitle(save ? "Save state" : "Load state")
                .setItems(items, (dialog, which) -> {
                    if (save) {
                        nativeSaveState(which);
                        Toast.makeText(this, "Saving slot " + (which + 1), Toast.LENGTH_SHORT).show();
                    } else {
                        if (!stateFile(which).exists()) {
                            Toast.makeText(this, "Slot " + (which + 1) + " is empty", Toast.LENGTH_SHORT).show();
                            return;
                        }
                        nativeLoadState(which);
                        Toast.makeText(this, "Loading slot " + (which + 1), Toast.LENGTH_SHORT).show();
                    }
                })
                .show();
    }

    private void showCheats() {
        String[] items = {
                "Refill health",
                "All keys",
                "All equipment",
                "Walk through walls",
                invincible ? "Invincible: ON" : "Invincible: OFF",
        };
        dialog()
                .setTitle("Cheats")
                .setItems(items, (dialog, which) -> {
                    switch (which) {
                        case 0:
                            nativeCheat('w');
                            toast("Health refilled");
                            break;
                        case 1:
                            nativeCheat('o');
                            toast("Keys added");
                            break;
                        case 2:
                            nativeCheat('W');
                            toast("All equipment");
                            break;
                        case 3:
                            nativeCheat('E');
                            toast("Walk through walls toggled");
                            break;
                        case 4:
                            invincible = !invincible;
                            nativeSetInvincible(invincible);
                            try {
                                IniEditor.setValue(new File(getFilesDir(), "zelda3.ini"),
                                        "Features", "Invincible", invincible ? "1" : "0");
                            } catch (Exception ignored) {
                            }
                            toast(invincible ? "Invincible on" : "Invincible off");
                            break;
                    }
                })
                .show();
    }

    private AlertDialog.Builder dialog() {
        return new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
    }

    private void toast(String text) {
        Toast.makeText(this, text, Toast.LENGTH_SHORT).show();
    }

    private File stateFile(int slot) {
        return new File(getFilesDir(), "saves/save" + slot + ".sav");
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private void hideSystemUi() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    private void showFatal(Throwable throwable) {
        try {
            TextView view = new TextView(this);
            view.setText("Zelda 3 stopped:\n\n" + Diag.stack(throwable)
                    + "\n\nThe same text is in Download/zelda3-crash.txt.");
            view.setTextSize(11);
            view.setTextColor(Color.WHITE);
            view.setBackgroundColor(Color.BLACK);
            ScrollView scroll = new ScrollView(this);
            scroll.addView(view);
            setContentView(scroll);
        } catch (Throwable ignored) {
            finish();
        }
    }

    public static native void nativeSetTouchButtons(int mask);
    public static native void nativeSaveState(int slot);
    public static native void nativeLoadState(int slot);
    public static native void nativeCheat(int code);
    public static native void nativeSetInvincible(boolean on);
    public static native void nativeSetPaused(boolean on);
}
