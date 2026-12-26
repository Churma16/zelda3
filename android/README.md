# Android app

An Android build of this fork. It runs the same C game code, so the fork's modern
features (widescreen, zoom out, the seamless overworld, detailed maps, the modern
menu, the item bar, lock-on, the jump, the horse, the secret gem, fast travel and
the bug fixes) are all present.

The player supplies their own US ROM. The app has no game data.

## Build

```sh
git submodule update --init --recursive
cd android
./gradlew assembleDebug
```

The APK is at `app/build/outputs/apk/debug/app-debug.apk`. It builds `arm64-v8a`
and `x86_64`. The GitHub workflow `.github/workflows/android.yml` builds it on
every push that touches the app or the game sources. Debug builds use the public
`android/debug.keystore`, so a newer debug APK installs over the previous one.

## Install and play

1. Install the APK.
2. Open the app, tap **Select ROM…**, and pick your `.sfc` or `.smc` file.
3. Tap **Play**. The first start builds `zelda3_assets.dat` from the ROM on the
   device; this takes a few seconds.
4. Pick a feature style in **Features** before playing: Modern (all features),
   Classic widescreen, or Classic (SNES 4:3). A change applies the next time the
   game starts.

Touch controls are on screen: a D-pad, A/B/X/Y, L/R, Start and Select. A Bluetooth
or USB controller also works, including vibration.

## Settings, cheats and save states

- **Settings** in the launcher: presets plus per-feature toggles for the modern
  features, the upstream QoL features and **Invincible**. Changes are written to
  `zelda3.ini` and apply the next time the game starts.
- **Settings in the game**: choose **Settings** in the in-game game menu, or
  choose the **Settings** entry in the modern start menu (from the top row of
  items, press Up, then A). A changed setting restarts the game in place and
  keeps your progress; closing it without changes resumes.
- **Game menu**: **MENU** on the touch overlay, or the controller's
  **Guide / Mode** button (and the Android **MENU** key), opens the in-game menu:
  - **Save state** / **Load state**: four slots in `saves/save0..3.sav`.
  - **Cheats**: refill health, all keys, all equipment, walk through walls, and
    an Invincible toggle that applies immediately and is saved to the ini.
  - **Settings**: opens the same settings screen.
  The game pauses while the menu is open. In a game-menu dialog, the controller
  A button confirms and B goes back.
- **Controller detection**: when an external gamepad/joystick is connected, the
  on-screen buttons are hidden and only the MENU button stays. Disconnecting it
  brings them back. Turn this off in **Settings → Android**.
- **Controller layout** in **Settings → Controls**:
  - **Default (positional)**: A = bottom, B = right, X = left, Y = top, as on the SNES.
  - **Xbox action**: X = attack, Y = use item, A = action/dash, B = map in
    play and **back/cancel** while a menu, file select, map, item bar or text box
    is open (the **B = back in menus** toggle, on for this layout). LB/RB = L/R,
    Start = menu, Back = Select.
  - **Xbox labels**: A = confirm/action, B = back/cancel (and the sword in
    gameplay), X = map, Y = item, LB/RB = L/R, Start = menu.
  The SNES B button is both the sword and the menu cancel, so "B = back" also
  means B attacks in gameplay. X cannot also be attack in that layout because
  it has to carry map.
  - **Per-button controller mapping** in **Settings → Controls**: choose the
    physical button for each SNES control (twelve rows). The result is written
    to `[GamepadMap] Controls` and overrides the preset layouts. The
    **Guide / Mode** button is reserved for the in-game menu.

## Saves

The game keeps its three save files in `saves/sram.dat` (8192 bytes), the same
format as an SNES `.srm`. **Import save** accepts an 8 KB `sram.dat` or `.srm`
(a file with a 512-byte copier header also works); the previous save is kept as
`saves/sram.dat.before-import`. **Export save** writes the current `sram.dat` to
the location you choose.

The modern features also keep map, horse and secret data in
`saves/modern-slot1..3.dat`. Importing only `sram.dat` leaves those empty for that
save; the game fills them as you play.

## How it is put together

- `app/jni/src/android_main.c` is `SDL_main`: it moves into the app's files folder
  and calls the game's `zelda3_main`.
- `app/jni/src/android_host.c` provides the host hooks the game asks for each frame
  (touch buttons, vibration, side insets, and the Android settings screen).
- `src/main.c` in the game treats Android like the iOS app for the mobile host:
  SDL renderer, fullscreen, screen-shaped aspect ratio, touch input and vibration.
- The ROM is copied into the app's private files folder. The game's own extractor
  (`src/extract.c`) validates it and builds `zelda3_assets.dat` there.
- The settings screen writes the stock `zelda3.ini`, so the presets are the same
  three styles the macOS launcher offers.
- `src/opengl.c` is not built on Android; the app uses SDL's renderer. The modern
  features do not need it, and this port does not expose the optional GLSL shaders.

## Known limits

- `arm64-v8a` and `x86_64` (the second is for emulators).
- A controller's **Guide / Mode** button is not delivered by every controller on
  every Android device; the on-screen MENU button always works.
- If the app stops, tap **Logs** in the launcher: it shows `crash.txt` and the
  game's own `last_output.log`.
- Saves live in the app's private folder; use **Import save** / **Export save**
  to move `sram.dat` in and out.
- No iCloud sync (that is Apple-only in this fork).
