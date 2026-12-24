# The iPad and iPhone build

`ios/Zelda3.xcodeproj` builds `Zelda3.app`: the game for the iPad, the iPhone and the iPhone Duo, iOS 27 and later. It has the game with a keyboard, a controller or on-screen controls ("On-screen controls" below), a setup that asks for the ROM, a save when the game loses the focus, the saves in iCloud (`docs/icloud-saves.md`), a settings screen over the game ("Settings"), and a picture that follows the window and the camera ("The window and the camera"). Where this file says iPad, the iPhone does the same, unless the text names a difference.

## What is in the app

- `Zelda3`: the game, with SDL2 built in. It links only system frameworks.
- `zelda3.ini`: the default settings (the template).
- The launcher's shared Swift code (`launcher/Sources/LauncherCore`, linked as a local package): the ROM check, the settings file and the save sync.
- The icon: `ios/Zelda3/Assets.xcassets`, drawn by `launcher/Scripts/make-icon.swift`.

## Build it

1. `tools/ios/build-sdl2.sh [iphoneos] [iphonesimulator]` builds SDL2 as a static library for the device and for the simulator (arm64) in `build/sdl2-ios`. It builds SDL2's own Xcode project. The SDL2 release is the one the Mac build uses (`tools/sdl2-source.sh`: the version, the SHA-256 and the download). It skips an SDK whose library of that version is already built.
2. `tools/ios/build-game.sh [iphoneos] [iphonesimulator]` builds the game as `build/ios/<sdk>/libzelda3.a`. It runs the Makefile's compile rules on a fresh copy of the sources, so the objects of a normal `make` stay as they are. It leaves out `src/opengl.c` and `src/glsl_shader.c`. It skips a library that is newer than the sources.
3. The Xcode project runs `build-game.sh` as its first build phase. Then it compiles `ios/Zelda3/` and links both libraries.

For the simulator:

```bash
xcodebuild -project ios/Zelda3.xcodeproj -scheme Zelda3 -configuration Debug -destination 'generic/platform=iOS Simulator' -derivedDataPath build/ios/DerivedData build
```

For a device. Xcode signs the app for the team in the project, with the iCloud entitlement (`ios/Zelda3.entitlements`). Other people must set their own first: see "Your own Apple account" below. The command registers a new device by itself; the device needs Developer Mode.

```bash
xcodebuild -project ios/Zelda3.xcodeproj -scheme Zelda3 -configuration Release -destination 'id=<UDID>' -derivedDataPath build/ios/DerivedData -allowProvisioningUpdates -allowProvisioningDeviceRegistration build
```

```bash
xcrun devicectl device install app --device <UDID> build/ios/DerivedData/Build/Products/Release-iphoneos/Zelda3.app
```

### Your own Apple account

The simulator needs no account. A real iPad or Apple TV needs a paid Apple developer account for the iCloud entitlement. Change these four things to your own:

1. The team: `DEVELOPMENT_TEAM` in `ios/Zelda3.xcodeproj` (Xcode: target Zelda3, Signing & Capabilities).
2. The bundle ID: `PRODUCT_BUNDLE_IDENTIFIER` in the same place.
3. The iCloud container: `iCloud.com.tenneytech.zelda3` in `ios/Zelda3.entitlements`, `ios/Zelda3TV.entitlements`, `ios/Info.plist` and `GameCloud.swift` (`launcher/Sources/LauncherCore`).
4. For a Mac launcher with iCloud, the same in `launcher/Zelda3Launcher.xcodeproj`, `launcher/Resources/Zelda3Launcher.entitlements` and `launcher/Resources/Info.plist`.

The same target also builds the Apple TV app: `docs/apple-tv-build.md`.

`build/` is git-ignored. Xcode's Metal Toolchain is not needed: the build leaves out SDL2's `.metal` source, because SDL2 has the compiled shaders in a header.

## The game's files

The game reads its settings, assets and saves from its current folder. In the app that is the app's Documents folder. The Files app shows it: On My iPad, then Zelda3.

1. Start the app. With no game data it shows the data screen (`DataScreen` in `Host.swift`, the Apple TV's screen with a ROM button).
2. The app gets `zelda3_assets.dat` from the player's own iCloud, where the Mac or another device put it (`docs/apple-tv-build.md`, "The game data comes from iCloud"). It asks each 5 seconds until the file is there. The player does nothing, and the device needs no ROM.
3. Or tap Choose ROM… and pick the US ROM (`.sfc` or `.smc`) in the file picker, which shows what the Files app shows: the device, iCloud Drive and other cloud folders. This way needs no Mac and no Apple Account. The read is coordinated (`NSFileCoordinator`), which brings a file from the cloud to the device first. The app checks the file (`RomCheck`) and copies it to the folder as `zelda3.sfc`. A wrong file gives a message, and the screen stays. The game then builds `zelda3_assets.dat` from the ROM.
4. The app writes `zelda3.user.ini` with the same first settings as the Mac's setup: the Modern style (`GameInstall.writeFirstSettings`). A settings file that is already there stays as it is. Then the game starts.

The player can also put `zelda3.sfc` in the folder with the Files app. Then the app shows no data screen, and writes the first settings in the same way. The saves come from iCloud. A `zelda3.user.ini` from the Mac can be copied by hand.

The app copies `zelda3.ini` at each start, so the template is always the one of the app.

A device with the ROM in its folder gives its `zelda3_assets.dat` to the player's iCloud. A device with no ROM only gets the file, so an old copy from iCloud never goes back over a newer one (`syncGameData` in `Host.swift`).

In the simulator the folder is on the Mac. Its path changes at each install:

```bash
xcrun simctl get_app_container booted com.tenneytech.zelda3 data
```

## What differs from the Mac

- `ios/Zelda3/main.c` is the app's `main`. SDL2 starts UIKit and calls it. It goes to the Documents folder, copies the template, runs the setup when the game data is missing (`Host_Setup`), syncs the saves (`Host_SyncSaves`) and calls the game's `main`.
- `ios/Zelda3/Host.swift` has the app's own screens and the sync, in Swift, with their C names in `Host.h`. The data screen is SwiftUI in a window of its own. `Host_Setup` runs the main run loop until the game data came from iCloud or the player chose a ROM.
- iPadOS ends an app that is not in front with no quit event. So the scene delegate asks the game for its autosave when the game loses the focus (`sceneWillResignActive:`; `Zelda3_Autosave` in `src/main.c`, with `Autosave = 1`), and then syncs the saves. A window of another app over the game takes the focus and leaves the app in the foreground, so a save at the background came too late or not at all.
- The game stands still while the app is not in front: the main loop runs no frames and pauses the sound while SDL2 marks the window minimized. The game's `main` has the name `zelda3_main` here: the build passes `-DZELDA3_MAIN=zelda3_main`, and `src/main.c` renames its `main` when `ZELDA3_MAIN` is set.
- The app ends itself when the game returns. SDL2 does not end an app when `main` returns, and the app would stay open on a black screen.
- The SDL renderer always draws, with Metal (`__IPHONEOS__` in `src/main.c`). iPadOS has no desktop OpenGL, so `OutputMethod = OpenGL` and `Shader` do nothing. The game draws in the app's whole window at its full resolution, so `Fullscreen`, `WindowSize` and `WindowScale` do nothing.
- A wide frame takes the shape of the device's screen. When `ExtendedAspectRatio` names a wide shape (`16:9`, `16:10`, `18:9`), the game uses the screen's own shape in its place, up to the widest frame the game can draw (448 pixels, 2:1, so an iPhone with a longer screen keeps narrow bars at the sides). `4:3` stays 4:3, and `ZoomOut` works as on the Mac.
- A frame with the screen's shape fills the screen to the last pixel. The frame has a whole, even number of pixels, so it is up to 2 pixels narrower than the screen's shape. The game then draws without the fixed shape (as `IgnoreAspectRatio = 1` does), and the picture stretches over that difference, under 1%. A frame that does not take the screen's shape (4:3, or the widest frame on a phone) keeps its bars.
- The SDL renderer's texture is larger than most frames: it also holds the zoomed frames and the detailed maps. With `LinearFiltering = 1` the filter reads one texel past the frame's right and bottom edges, where an older, larger frame can lie. So each frame also writes a copy of its last column and row there (`SdlRenderer_EndDraw` in `src/main.c`). The Mac's `OutputMethod = SDL` uses the same code.
- `ios/Zelda3/SceneDelegate.m`: iOS 27 stops an app that is built with the iOS 27 SDK and does not use the scene life cycle. SDL2 2.32.10 does not use it. `ios/Info.plist` names a scene delegate, and the delegate gives the app's one scene to each SDL2 window when the window shows. It also makes the window the key window, because SDL2's own call comes before the window has a scene.
- The app's `main` waits for the scene first (`Host_WaitForScene` in `ios/Zelda3/Host.swift`). SDL2 starts `main` from a timer, and the system gives the app its scene on its own time. At one start in the Apple TV simulator the scene came 140 ms after `main` began: SDL2's window showed before the delegate watched for it, so it got no scene, and the screen stayed a blurred picture while the game ran. A setup screen would not show either, because it needs the scene. At the 17 other starts the scene came first, by 12 to 15 ms at the 5 starts that were timed.
- The app is landscape only and asks for the full screen (`UIRequiresFullScreen`). The build warns that iOS 26 deprecates this key. iOS 27 ignores it: the player can resize the app's window on an iPad, and the game follows ("The window and the camera"). The key is still there, because no build without it is tested.

## Controls

- A hardware keyboard: the keys of `[KeyMap]`, as on the Mac.
- A controller that iPadOS supports (Xbox, PlayStation, Switch Pro, MFi): the buttons of `[GamepadMap]`. SDL2 reads it through the GameController framework. SDL2's own USB and Bluetooth drivers (HIDAPI) are off on iOS.
- `[GamepadMap]` names a button by its place, as on an Xbox controller: `B` is the right button of the four and `A` the bottom one. So the default map puts the game's A on the right button of every controller, where a SNES pad has its A. A Switch controller has the letters the other way round (A at the right, X at the top), and SDL2 names its buttons by their letters unless the app says no. The app says no (`SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS` = `0` in `ios/Zelda3/main.c`), so one map fits every controller.
- The on-screen controls, for a player with no controller. See the next section.
- A touch beside the on-screen controls arrives as a mouse click, and the game does nothing with a click in full screen. The touch shows the gear button of the settings screen.

### On-screen controls

At the left: the D-pad (eight directions), L above it, and Select at the bottom. At the right: X, Y, A and B, R above them, and Start at the bottom. They are over the game, half transparent, and a button that is down is lighter.

Settings → On-Screen Controls says when they show:

| Choice | The controls show | Default on |
|---|---|---|
| Automatic | while no controller is connected | the iPhone |
| On | always | |
| Off | never | the iPad |

Each device keeps its own choice, in the app's defaults (`touchControls`) and not in `zelda3.user.ini`. A change needs no new start of the game.

How it works (`ios/Zelda3/TouchControls.swift`):

- The game's loop asks `Host_TouchButtons` each frame and adds the answer to the keyboard and the controller. The bits are the game's own buttons, so `[KeyMap]` and `[GamepadMap]` do not change them.
- One view reads all fingers, so a thumb can roll from one button to the next. The finger that starts on the D-pad steers until it lifts, also when it slides off. A tap that is shorter than a frame still counts for one frame.
- A button is 60 points wide, or less on a small window. The layout stays inside the safe area.
- The view is in the view that SDL2 draws in (`gameView` in `Host.swift`), as the gear is. So both turn and resize with the game, and the settings screen is above them. The game makes a new window at each start, and the controls move to it.

### The window and the camera

The size of the window and the place of the camera change while the game runs: at the hinge of an iPhone Duo, at a turn of the device, in a resized window on an iPad. So the app reads both each frame and keeps neither.

- `FitFrameInWindow` in `src/main.c`: the frame has the shape of the screen at the start of the game. It fills a window whose shape is within 5% of its own, and keeps its shape with bars in every other window. The two screens of an iPhone Duo have almost the same shape, so the frame fills both.
- `Host_SideInsets` gives the safe area at the left and at the right, each on its own. The HUD in the corners (`WidescreenHud = 1`) moves in by that space: `g_host_side_insets`, which `ZeldaDrawPpuFrame` adds to the PPU's `hudCutLeft` and `hudCutRight`. Without that key the HUD stays in the middle of the picture. The picture itself goes on under the camera.

## Settings

The iPad and the iPhone have no launcher. The settings are a screen over the game, and the game is the app's only window.

For the player:

1. Touch the screen. A gear button shows at the top right for 4 seconds. It also shows for 4 seconds when the game starts.
2. Touch the gear. The game stands still, and the Settings panel shows over it. With a controller and the modern start menu, there is a second way: press Start, press up from the highest item of a column to the Settings entry, and press A.
3. Choose a style (Modern, Classic widescreen, Classic), turn on Orchestral Music (`docs/icloud-music.md`), choose Link's look (`docs/icloud-sprites.md`), open Controller Buttons, choose when the on-screen controls show, or open a group under "Every setting" (Modern, General, Graphics, Sound, Features).
4. Touch Done, or touch outside the panel. The game goes on at the same place. After a change it starts again in place first: about a second of black, then the same frame with the new settings.

Controller Buttons shows the controller's name, and the 12 places of `[GamepadMap]` `Controls` with what each does in the game. For a Switch controller (a Switch Pro Controller, a pair of Joy-Cons, or a pad that iPadOS takes as one, such as an 8BitDo pad in Switch mode) the rows show the letters on the controller: the file's `B` shows as A, `A` as B, `Y` as X and `X` as Y. For every other controller they show the file's names. Touch a row, then press the button on the controller. A button that is down when you touch the row counts only after it was up. A button that another row had changes places with it, because the game gives a controller button to one place only. Reset to Defaults writes the template's map.

The screen shows the settings that work on an iPad. It leaves out `Fullscreen`, the window size and scale, `IgnoreAspectRatio`, `OutputMethod`, the shader and other files, `DisplayPerfInTitle`, `CompanionApi`, the numbers that only the Mac's Advanced window edits, and the keyboard map. The aspect ratio is one switch, "Wide picture": on writes `16:9`, and the game then takes the screen's own shape.

How it works:

- `ios/Zelda3/Settings.swift` has the gear and the screen. The gear is a button in SDL2's own view (`gameView`), placed by the safe area. The screen is SwiftUI in a `UIWindow` of its own over SDL2's window. Until 2026-12-24 the gear had a small window too: on an iPhone Duo it drew half its width beside the place that took the touch.
- The settings model is the Mac launcher's: `SettingsStore`, `SettingsSchema`, `Preset` and `GamepadButtons` in `LauncherCore`. `SettingsStore` moved there from the Mac app target for this.
- The game's loop asks the app each frame (`Host_WantsSettings` in `src/main.c`, `__IPHONEOS__`). That call shows and hides the gear; a touch is SDL2's mouse button (`Host_Touched` in `ios/Zelda3/main.c`). The start menu's Settings entry asks with a flag of the game (`g_host_wants_settings` in `src/modern_menu.c`; the entry shows only where the host sets `g_host_has_settings`, so the Mac game has none). When the player touched the gear or chose the entry, the loop pauses the sound and calls `Host_Settings`, which runs the run loop until the screen closes. `Host_Settings` then waits up to a second until no controller button is down: the button that closed the screen must not reach the game as a new press. So the game stands still under the screen with no flag of its own. The call comes from the game's loop and not from a block on the main queue: a run loop inside such a block does not run later blocks, and SwiftUI stops.
- `Host_Settings` runs the run loop in the default mode for 5 ms and then empties the tracking mode, as SDL2's own event pump does. With the default mode alone a list stops at the end of a drag.
- The game reads its settings once, at the start. So after a change it starts again in the same process: `Host_Settings` returns true, the loop ends as at a quit (the autosave of slot 0 with `Autosave = 1`, the window, `SDL_Quit`), and `ios/Zelda3/main.c` calls `zelda3_main` again while `Zelda3_StartsAgain` says so. The second run parses the file from nothing (`ParseConfigFile` clears the last parse), skips the assets and `ZeldaInitialize`, opens SDL2 and the window again, and calls `ZeldaResetKeepState` in place of the autosave load: a snapshot to a temporary file, a reset of the machine, and the snapshot back. The player is at the same frame, with or without `Autosave`.
- The capture reads the controller through SDL2 (`Host_ControllerButton` in `ios/Zelda3/main.c`): the first button that is down, by its `[GamepadMap]` name, with a trigger as `L2` or `R2` from the level where the game presses it.
- `Host_Controller` gives the first controller's name and whether SDL2 takes it as a Switch controller. The screen then shows each button through `GamepadButtons.nintendoLetter`; the file keeps the names by place.
- The app sets the button-label hint before each start of the game, also before a start in place: `SDL_Quit` clears the hints, and SDL2 reads this one when `SDL_Init` loads its controller maps.

## Checked in the simulator (iPad Pro 11-inch (M5), iOS 27.3)

- With no ROM: the ROM screen shows, and Choose ROM… opens the file picker. For a pick, see "The ROM from the Files app" below.
- With only the ROM in the folder: the app writes `zelda3.user.ini` with the Modern style, and the game starts.
- The Home button: the game saves slot 0 and stands still (0.12 s of CPU time in 5 s). Back in front it runs again (1.03 s in 5 s).
- iCloud: the simulator has no account. The app prints `iCloud: not available` and goes on.
- With the ROM: the game builds `zelda3_assets.dat`, byte-equal to the Mac's file.
- With the template only: the intro plays, 256 x 224, with bars at the sides.
- With a copy of the player's `zelda3.user.ini` and `saves`: the save loads, and the picture fills the screen, with the HUD corners and the zoom out. One room is checked.
- The edges of the picture, 2026-12-15, after a few wrong pixels showed at the bottom and right edges on the iPad: a test build filled the texture with magenta. Before the fix, a full-size screenshot (2420 x 1668) showed 4 pixels of black at the left and at the right, and magenta in the frame's last 2 pixels at the right and at the bottom. With the fix it shows no black and no magenta at any edge. The build without the test colour shows the picture up to all four edges.
- Speed: 59.9 frames per second. The companion API drops a silent client after 600 frames, and that takes 10.01 s.
- A key press reaches the game: `p` pauses the game and `p` again continues it. The simulator tool sends a key down and up in the same millisecond, so a held key (to walk) is not checked.
- A controller that is connected to the Mac shows as an SDL2 controller in the simulator. No button press is checked.

The settings screen, 2026-12-15:

- A touch shows the gear at the top right, and it hides after 4 seconds. A touch on the gear shows the panel over the dimmed game.
- A close with no change: the game goes on in the same process with no restart, the title screen moves again (two screenshots 0.8 s apart differ), and `p` pauses it (they are equal). So the keyboard reaches the game after the screen.
- Modern to Classic in a dungeon room with the save menu open: after about a second the same room shows 4:3 with bars, not zoomed, with the same menu. Back to Modern: the wide zoomed room. That screenshot and one from a fresh start of the app with the same save differ in 8432 of 4 million pixels (the torches and the sprites move). The process is the same one each time.
- After a restart in place the title screen moves and `p` pauses it.
- The style rows write the style's values (`LockOn = 1`, `Jump = 1`, `ExtendedAspectRatio = 16:9` and the rest for Modern). A switch in the Modern group changes the style line to "Custom: the settings match no style." Rows whose need is off are grey, with the need under them. A list scrolls and comes to rest.
- Controller Buttons shows the 12 rows with the file's buttons. A touched row shows "Press a button…". The simulator lists one controller ('Gamepad') with no pad on the Mac, so the "No controller is connected." text and a real button press are not checked.
- A button press in Controller Buttons, 2026-12-23, with a virtual controller of SDL2 (`docs/apple-tv-build.md`, "Checked: Controller Buttons"): A goes to the touched row, and the row that had A gets the old button. Reset to Defaults brings the template's order back.

The start menu's Settings entry, 2026-12-17 (iPad Pro 11-inch simulator, the Debug build):

- The gear way works as before: a touch shows the gear, a touch on the gear shows the panel with Controller Buttons, and Done closes it. The settings file keeps its date after a close with no change, and the process is the same one.
- The simulator tool cannot hold a key, and the game reads its buttons once a frame. So the test held the game's buttons with the debugger: `lldb -p <pid>` on the simulator's process, `expr -- *(int *)&g_input1_state = <bits>`, detach, and the same with 0 (bits: Start 8, up 16, down 32, A 256).
- Start opens the start menu, and its title line shows "Inventory" and a "Settings" box. Up from the top row puts the cursor on Settings: the box has the gold border, no item is chosen, and the hint reads "A Open, d-pad Back, Start Close". A shows the settings panel over the menu. Done closes it, the menu is still open, and down puts the cursor back on the item.
- Not checked: a real controller, and so the wait for the button to come up.

The controller's letters, 2026-12-16:

- SDL2's map for the GameController framework's Switch Pro Controller, printed by a test build at the game's first frame: `a:b1,b:b0` (by place) at the app's start and again after a restart in place. A Mac program with the same SDL2 release prints `a:b0,b:b1` (by letter) with no hint, `a:b1,b:b0` and `x:b3,y:b2` with the hint at `0`, the default again after `SDL_Quit`, and the same map with and without the hint for an Xbox controller.
- Controller Buttons shows "Controller: Gamepad" (the simulator's controller) and B, A, Y, X in the rows A, B, X, Y. A test build that takes the controller as a Switch controller shows A, B, X, Y there.
- No Switch controller is checked: the simulator has none. The "Not connected" text is not checked: the simulator always has a controller.

The on-screen controls and the iPhone layout, 2026-12-24 (iPhone Duo and iPad Pro 11-inch simulators, iOS 27.3, the Debug build):

- The simulator always has a controller, so Automatic hides the controls there. To test them, stop the app, write the choice, and start the app: `xcrun simctl spawn <device> defaults write "<data folder>/Library/Preferences/com.tenneytech.zelda3" touchControls On`.
- iPhone Duo closed, half open (110 degrees) and open: the picture fills the screen, and the game goes on when the hinge moves. The controls move to their new places. Closed, the magic meter and the item box are clear of the camera, which covered them before; open, the HUD is back in the corner.
- Two fingers at once, down on the D-pad and B: Link walks down with the sword out.
- Automatic: with the simulator's controller the controls are hidden. With no controller they show. That case is faked: the debugger made `Host_Controller` return nil.
- Settings on the closed Duo: a change to Classic and Done starts the game again in place, in the same process. The picture is 4:3 with bars, the controls are back, and the D-pad walks Link.
- The ROM screen fits the closed Duo and is clear of the camera.

The game data from iCloud, 2026-12-24 (iPhone Duo simulator, closed):

- With no game data the data screen shows, clear of the camera. The simulator has no iCloud account, and the screen says so. Choose ROM… opens the file picker.
- A throwaway build with a local file in place of iCloud's answer: after 3 seconds the screen closes, `zelda3.user.ini` has the Modern style, and the game starts with no ROM in the folder.
- iCloud holds the game data: the Mac's launcher got it with `--cloud-game-data get`, byte-equal to the Mac's file.
- The Apple TV simulator shows its data screen as before.
- iPad: the controls are off by default, and On shows them. In resized windows of 436 x 886 and 848 x 907 points the picture keeps its shape with bars, and the controls and the gear are inside the window.
- The rest of the game is unchanged: 72 headless pictures and 6 end states (Modern and Classic, reference saves 0, 2 and 8) are byte-equal to the build before, and `--verify` in Classic has no failure.

## Checked on an iPad Pro (iPad17,2)

With the first build (step 1 only), and copies of the Mac's ROM, settings and saves:

- The signed Release build installs and starts. The game builds its data and loads slot 0.
- The picture fills the screen: two screenshots of 2816 x 1940 show the game with 5 black columns at each side (from rounding) and no black rows.
- A hardware keyboard works: the player loaded reference saves with it.

With the build of 2026-12-15 (setup, save at focus loss, iCloud), and the same files:

- The game starts and loads slot 0. A screenshot of 2816 x 1940 shows the game with its save menu.
- The game saves when another app takes the focus: the console prints `*** Saving slot 0`. With the save at the background only, a window of Settings over the game caused no save.
- The saves cross to the Mac and back in 4 to 6 seconds, and the game loads a newer autosave at once (`*** Loading slot 0`). The runs are in `docs/icloud-saves.md`.

With the build of 2026-12-15 (settings screen) and a wired 8BitDo SN30 controller:

- The game takes the controller. The settings screen opens and saves. X and Y, and A and B, were swapped: SDL2 named the buttons by their letters, as for a Switch controller, and the map goes by place, so the pad's B did the game's A and the pad's Y the game's X. The app now asks SDL2 for the names by place (see Controls). Which kind of controller iPadOS takes this pad as is not read from the iPad: the pattern of the fault fits a Switch controller.

## The ROM from the Files app, in the simulator

2026-12-24, iPhone 18 Pro and iPad Pro 11-inch (M5, the app in a window), with no game data in the app. The test files were in the simulator's On My iPhone and On My iPad: the folder `File Provider Storage` in the group container `group.com.apple.FileProvider.LocalStorage` (`xcrun simctl get_app_container <device> com.apple.DocumentsApp groups`).

- iPhone: the picker lists the files. A wrong `.sfc` gives "This is not the US version, so the game cannot use it.", and the screen stays. The next pick, the US ROM, starts the game.
- iPhone: an `.smc` file with the 512-byte header, in a folder, starts the game.
- iPad: the US ROM starts the game.
- After each good pick `zelda3_assets.dat` is byte-equal to the Mac's file.

## Not checked

- A pick on a real iPhone or iPad, and a pick of a file that is in iCloud Drive or another cloud folder and not on the device yet. The simulator has no cloud folder.
- On the iPad: the frame rate (Instruments did not attach to the process; the game paces itself at 60 by a timer), the sound.
- The fix for the controller's letters on the iPad with the SN30: the buttons in play, the name and the letters in Controller Buttons.
- The button capture with a real controller.
- A restart in place outdoors, on a detailed map, and while the horse is out. The snapshot is the one that the autosave uses, with the horse's block when `Horse` is on in the new settings.
- The game data from a real iCloud account on an iPhone or an iPad. The Apple TV has it checked, with the same code.
- The on-screen controls and the iPhone layout on a real device: how the buttons feel under the thumbs and whether the thumbs reach them.
- An iPhone with one long screen and a Dynamic Island, also in the simulator.
- Sound in the simulator: the audio device opens with no error, but nobody listened.

## Known limits

- The app is landscape only. An open iPhone Duo that is held upright shows the picture in the middle, with black above and below.
- With `Autosave = 0` the app saves nothing when the game loses the focus. The game's own save (`sram.dat`) is written when the player saves.
- The data screen shows the status bar, and it has no way out but the game data or a ROM.
- A controller opens the settings screen only through the modern start menu's Settings entry, so not in a style without that menu. The panel itself still needs a touch: iPadOS gives a controller no focus in an app's lists. No key opens the screen.
- The Classic style turns `Autosave` off, as on the Mac. The iPad app then saves nothing at a focus loss, and the next start of the app shows the title screen. General → Autosave turns it on again.
- Each restart in place keeps the text of the last settings file in memory (some KB). The game's parser never frees it.
- `CompanionApi` listens on the iPad's own `127.0.0.1`, so a program on another device cannot read it. In the simulator that is the Mac's `127.0.0.1`: the app and the Mac game cannot both use the same port.
