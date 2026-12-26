package com.churma.zelda3;

import android.app.AlertDialog;
import android.app.Dialog;
import android.content.Intent;
import android.graphics.Color;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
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
import java.util.concurrent.CountDownLatch;

public class GameActivity extends SDLActivity {
    private static final int REQ_SETTINGS = 1001;
    private static volatile GameActivity instance;
    private static volatile CountDownLatch settingsLatch;
    private static volatile boolean settingsChanged;
    private static volatile boolean settingsResultKnown;
    private static volatile boolean activityResumed;
    private static volatile boolean windowFocused;
    private static volatile int pauseGeneration;

    private TouchControlsView touchControls;
    private boolean invincible;
    private boolean menuOpen;
    private AlertDialog gameMenuDialog;
    private InputManager inputManager;
    private boolean controllerConnected;
    private boolean hideTouchWithController;
    private volatile boolean settingsFromMenu;
    private int settingsRequestGeneration;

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
        instance = this;
        nativeInit();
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
        windowFocused = hasFocus;
        if (hasFocus) hideSystemUi();
        maybeFinishSettings();
    }

    @Override
    protected void onResume() {
        super.onResume();
        activityResumed = true;
        hideTouchWithController = getSharedPreferences("zelda3", MODE_PRIVATE)
                .getBoolean("hideTouchWithController", true);
        if (settingsLatch != null && !settingsResultKnown)
            finishSettingsWait();
        if (inputManager != null) {
            inputManager.registerInputDeviceListener(inputDeviceListener, null);
            updateControllerState(true);
        }
        maybeFinishSettings();
        scheduleSettingsFallback();
    }

    @Override
    protected void onPause() {
        pauseGeneration++;
        activityResumed = false;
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
        boolean wasConnected = controllerConnected;
        controllerConnected = connected;
        if (touchControls != null)
            touchControls.setControlsHidden(hideTouchWithController && connected);
        if (connected == wasConnected) return;
        if (notify && hideTouchWithController)
            toast(connected ? "Controller connected — touch controls hidden"
                    : "Controller disconnected — touch controls shown");
    }

    @Override
    public void onBackPressed() {
        finish();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int keyCode = event.getKeyCode();
        if (keyCode == KeyEvent.KEYCODE_BUTTON_MODE || keyCode == KeyEvent.KEYCODE_MENU) {
            if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0 && !menuOpen)
                showGameMenu();
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_SETTINGS) {
            settingsChanged = resultCode == RESULT_OK && data != null
                    && data.getBooleanExtra(SettingsActivity.EXTRA_CHANGED, false);
            settingsResultKnown = true;
            maybeFinishSettings();
            scheduleSettingsFallback();
        }
    }

    @Override
    protected void onDestroy() {
        if (instance == this) instance = null;
        if (settingsLatch != null) {
            settingsChanged = false;
            settingsResultKnown = false;
            finishSettingsWait();
        }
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
        Button save = menuButton("Save state", () -> showStateSlots(true));
        layout.addView(save);
        layout.addView(menuButton("Load state", () -> showStateSlots(false)));
        layout.addView(menuButton("Cheats", this::showCheats));
        layout.addView(menuButton("Settings", this::requestSettingsFromMenu));

        gameMenuDialog = showDialog(dialog()
                .setTitle("Game menu")
                .setView(layout)
                .setNegativeButton("Resume", null)
                .setOnDismissListener(d -> {
                    gameMenuDialog = null;
                    menuOpen = false;
                    if (!settingsFromMenu) nativeSetPaused(false);
                }));
        save.requestFocus();
    }

    private void requestSettingsFromMenu() {
        final int generation = ++settingsRequestGeneration;
        settingsFromMenu = true;
        AlertDialog dialog = gameMenuDialog;
        if (dialog != null) dialog.dismiss();
        nativeRequestSettings();
        getWindow().getDecorView().postDelayed(() -> {
            if (settingsFromMenu && settingsRequestGeneration == generation
                    && settingsLatch == null && activityResumed) {
                settingsFromMenu = false;
                nativeSetPaused(false);
            }
        }, 1500);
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

        showDialog(dialog()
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
                }));
    }

    private void showCheats() {
        String[] items = {
                "Refill health",
                "All keys",
                "All equipment",
                "Walk through walls",
                invincible ? "Invincible: ON" : "Invincible: OFF",
        };
        showDialog(dialog()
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
                }));
    }

    private AlertDialog showDialog(AlertDialog.Builder builder) {
        final AlertDialog dialog = builder.create();
        dialog.setOnKeyListener((d, keyCode, event) -> {
            if (event.getAction() == KeyEvent.ACTION_DOWN) {
                if (keyCode == KeyEvent.KEYCODE_BUTTON_A) {
                    if (d instanceof Dialog)
                        dispatchSynthetic((Dialog) d, KeyEvent.KEYCODE_DPAD_CENTER);
                    return true;
                }
                if (keyCode == KeyEvent.KEYCODE_BUTTON_B) {
                    d.dismiss();
                    return true;
                }
            }
            return false;
        });
        dialog.show();
        return dialog;
    }

    private void dispatchSynthetic(Dialog dialog, int keyCode) {
        dialog.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, keyCode));
        dialog.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, keyCode));
    }

    private AlertDialog.Builder dialog() {
        return new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
    }

    static boolean showSettingsBlocking() {
        GameActivity activity = instance;
        if (activity == null || activity.isFinishing() || !activityResumed) {
            if (activity != null) unpauseAfterMenuSettings(activity);
            return false;
        }
        final GameActivity target = activity;
        final CountDownLatch latch = new CountDownLatch(1);
        final int pauseAtLaunch = pauseGeneration;
        settingsChanged = false;
        settingsResultKnown = false;
        settingsLatch = latch;
        target.runOnUiThread(() -> {
            if (!activityResumed || target.isFinishing() || target.isDestroyed()) {
                settingsResultKnown = false;
                finishSettingsWait();
                return;
            }
            try {
                target.startActivityForResult(new Intent(target, SettingsActivity.class), REQ_SETTINGS);
                target.getWindow().getDecorView().postDelayed(
                        () -> failLostSettingsLaunch(latch, pauseAtLaunch), 5000);
            } catch (Throwable t) {
                Diag.crash(target, t);
                settingsResultKnown = false;
                finishSettingsWait();
            }
        });
        try {
            latch.await();
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            unpauseAfterMenuSettings(target);
            return false;
        }
        unpauseAfterMenuSettings(target);
        return settingsChanged;
    }

    private static void unpauseAfterMenuSettings(GameActivity target) {
        if (target.settingsFromMenu) {
            target.settingsFromMenu = false;
            nativeSetPaused(false);
        }
    }

    private static void failLostSettingsLaunch(CountDownLatch latch, int pauseAtLaunch) {
        if (settingsLatch == latch && !settingsResultKnown && activityResumed
                && pauseGeneration == pauseAtLaunch) {
            settingsResultKnown = false;
            finishSettingsWait();
        }
    }

    private static void maybeFinishSettings() {
        CountDownLatch latch = settingsLatch;
        if (latch != null && settingsResultKnown && activityResumed && windowFocused) {
            settingsLatch = null;
            latch.countDown();
        }
    }

    private void scheduleSettingsFallback() {
        if (settingsLatch == null || !settingsResultKnown) return;
        getWindow().getDecorView().postDelayed(() -> {
            if (settingsLatch != null && settingsResultKnown) {
                windowFocused = true;
                maybeFinishSettings();
            }
        }, 400);
    }

    private static void finishSettingsWait() {
        CountDownLatch latch = settingsLatch;
        settingsLatch = null;
        if (latch != null) latch.countDown();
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
    public static native void nativeInit();
    public static native void nativeRequestSettings();
}
