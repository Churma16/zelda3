# The Apple TV build

`ios/Zelda3.xcodeproj` builds `Zelda3.app` also for tvOS 27 and later. It is the same target and the same code as the iPad app (`docs/ipad-build.md`): the target has iOS and tvOS as its platforms.

State on 2026-12-23: the game runs on a real Apple TV 4K and in the Apple TV simulator, and the app gets its game data from iCloud. The saves, the music and the character sprites sync through CloudKit, and the app has the settings screen. What is not checked on the real Apple TV is in the lists below.

## What is in the app

- `Zelda3`: the game, with SDL2 built in.
- `zelda3.ini`: the default settings (the template).
- No game data and no ROM. The app must be free of them, because other people get the app. Each player's game data comes from that player's own iCloud ("The game data comes from iCloud").

## Build it

The scripts of the iPad build take the SDK names:

1. `tools/ios/build-sdl2.sh appletvos appletvsimulator` builds SDL2's "Static Library-tvOS" target into `build/sdl2-ios/<sdk>/libSDL2.a`. Each SDK has its own `VERSION` stamp, so one SDK builds without the others.
2. `tools/ios/build-game.sh appletvos appletvsimulator` builds the game as `build/ios/<sdk>/libzelda3.a` for `arm64-apple-tvos27.0`. The Xcode project runs it for the SDK that it builds for.

For the simulator:

```bash
xcodebuild -project ios/Zelda3.xcodeproj -scheme Zelda3 -configuration Debug -destination 'generic/platform=tvOS Simulator' -derivedDataPath build/ios/DerivedData build
```

The app is `build/ios/DerivedData/Build/Products/Debug-appletvsimulator/Zelda3.app`. The tvOS simulator runtime is a download of its own (`xcodebuild -downloadPlatform tvOS`, 3.8 GB).

For a real Apple TV, pair it with Xcode first (Apple TV: Settings, Remotes and Devices, Remote App and Devices; Xcode: Devices and Simulators). `xcrun devicectl list devices` gives its UDID. Xcode registers the Apple TV and makes the profile at the first build:

```bash
xcodebuild -project ios/Zelda3.xcodeproj -scheme Zelda3 -configuration Release -destination 'platform=tvOS,id=<UDID>' -derivedDataPath build/ios/DerivedData -allowProvisioningUpdates -allowProvisioningDeviceRegistration build
```

```bash
xcrun devicectl device install app --device <UDID> build/ios/DerivedData/Build/Products/Release-appletvos/Zelda3.app
```

```bash
xcrun devicectl device process launch --device <UDID> com.tenneytech.zelda3
```

Look at the Apple TV from the Mac:

- The screen: `xcrun devicectl device capture screenshot --device <UDID> --destination <file.png>`.
- The game's folder: `xcrun devicectl device info files --device <UDID> --domain-type appDataContainer --domain-identifier com.tenneytech.zelda3 --subdirectory Library/Caches`. `devicectl device copy from` with the same domain copies a file to the Mac.

## What differs from the iPad

- **The game's folder.** A tvOS app has no Documents folder and no Files app. The game's folder is `Library/Caches` (`kGameFolder` in `ios/Zelda3/main.c`, `gameFolder` in `ios/Zelda3/Host.swift`). tvOS can empty that folder while the app does not run.
- **No ROM screen.** tvOS has no file picker. With no game data in the folder, `Host_Setup` shows the data screen (`DataScreen` in `Host.swift`) until the data came from iCloud. Then it writes the first settings (the Modern style).
- **The saves sync through CloudKit only.** `Host_SyncSaves` runs the same whole sync as on the iPad (`SaveSync.runAll`), and its iCloud Drive part does nothing on tvOS. It runs at the start, when the game loses the focus (after the autosave) and when it gets the focus back. So the Apple TV has the saves of the Mac and the iPad, and its saves come back after tvOS emptied the folder. Details, and what to do before the first install on an Apple TV that has saves: `docs/icloud-saves.md`, "The Apple TV: the saves in CloudKit".
- **Its own entitlements**, `ios/Zelda3TV.entitlements`: CloudKit only. The iPad's file also has iCloud Drive, which tvOS does not have.
- **The settings screen has no gear.** It is the iPad's screen (`ios/Zelda3/Settings.swift`), and tvOS moves its focus with the Siri Remote or a controller. See "The settings screen" below.
- **The Siri Remote is no controller of the game.** `main.c` sets `SDL_HINT_TV_REMOTE_AS_JOYSTICK` to `0` before each start of the game. SDL2 would else give the game the remote as a pad with three buttons.
- **No Trash.** `SettingsStore.restoreAllDefaults` removes the settings file on tvOS.
- **No CoreMotion.** The project links it only for iOS (`ZELDA3_IOS_FRAMEWORKS`).
- **Its own icon.** A tvOS icon is wide (400 x 240) and has layers, which tvOS moves apart when the icon has the focus. The set is `App Icon & Top Shelf Image.brandassets` in `ios/Zelda3/Assets.xcassets`: the Triforce is the front layer, the green is the back layer, and the two Top Shelf pictures show both. `launcher/Scripts/make-icon.swift` draws all of them. The target names the set for tvOS only (`"ASSETCATALOG_COMPILER_APPICON_NAME[sdk=appletv*]"`).
- SDL2 defines `__IPHONEOS__` on tvOS too (and `__TVOS__`), so each `__IPHONEOS__` path of `src/main.c` applies: the SDL renderer, full screen, a frame in the shape of the screen, the autosave.

## The settings last

tvOS can empty the game's folder, and it keeps the app's defaults (`UserDefaults`) as long as the app is installed. So `GameInstall.keepSettings` (LauncherCore) copies `zelda3.user.ini` there, and writes the file again from the copy when it is gone. It runs at the start, before the first settings are written, and each time the game loses or gets the focus. It needs no iCloud, and each Apple TV keeps its own settings. tvOS warns at 512 KB of defaults and ends the app at 1 MB; the file has about 12 KB.

Checked in the simulator (2026-12-23): the game's folder emptied between two starts, with only the game data put back, and only the settings file gone. Both times the file came back byte-equal, also with a change made just before the app lost the focus. Unit test: `theSettingsComeBackAfterTheFolderIsEmptied`. Not checked: tvOS emptying the folder by itself on the real Apple TV.

## The settings screen

For the player, two ways in:

1. With a controller and the modern start menu: press Start, press up from the highest item of a column to the Settings entry, and press A.
2. In every style and on every screen of the game: press Play/Pause on the Siri Remote.

The game stands still, and the screen shows over the dimmed game. Move with the remote or the controller's d-pad, and choose with the remote's click or A. Back (the controller's B) goes one page back. Back on the first page, or the Done button, closes the screen. After a change the game starts again in place, as on the iPad (`docs/ipad-build.md`, "The settings screen").

What differs from the iPad's screen (`#if os(tvOS)` in `Settings.swift`):

- Controller Buttons keeps the focus on the row that waits. A press on a controller reaches the page two times: as the button to use (SDL2, `Host_ControllerButton`) and as a focus move, a choice or Back (tvOS). So from the choice of a row until 0.3 seconds after the button is up again, every other row is off and Back does not leave the page. Back on the remote ends the wait with no change. The controller's B, which is Back for tvOS, becomes the row's button.
- A percent setting is a list of values in steps of 5, because tvOS has no stepper. A list of choices shows on a page of its own, with no mark on the value in use.
- The game is darker behind the screen (85 % black, 50 % on the iPad): a list on tvOS has no ground of its own.

How the remote's button reaches the app (`Host_WantsSettings`):

- SDL2's view controller is a `GCEventViewController` that keeps the game controllers' presses away from the views, and a real Siri Remote is a game controller. So the app reads the button itself: `GCController`'s micro gamepad, `buttonX`, on a controller with no extended gamepad.
- The simulator's remote is no game controller. Its press comes to the game's window as a `UIPress`, and a tap recognizer for `.playPause` on that window takes it. The game makes a new window at each start, so the app adds the recognizer to each one.
- The settings screen is a window of its own with a `UIHostingController`, which is no `GCEventViewController`. So tvOS's focus engine gets the remote and the controllers there.
- After the screen closes, the app waits up to a second until no controller button is down, and takes the remote's button as down. So the press that closed the screen opens nothing and is no new press in the game.

## The game data comes from iCloud

The Mac app and the iPad app give the player's `zelda3_assets.dat` to iCloud. The Apple TV app gets it there. The player sets nothing up: each device must be signed in to the same Apple Account.

- **Where.** The player's private CloudKit database of the container `iCloud.com.tenneytech.zelda3`: one record with the name `zelda3_assets.dat` and the type `GameFile`. It has the file (`file`, an asset) and the file's SHA-256 (`sha256`). iCloud Drive is not used, because a tvOS app cannot read it (Apple's Technical Q&A QA1935).
- **The code.** `GameCloud` in `launcher/Sources/LauncherCore/GameCloud.swift`. `put` gives a file when iCloud's hash differs. `get` writes the file when the hash differs from the file that is there. `share` is `put` for moments that repeat: it asks iCloud only for a file with a new date.
- **The Mac launcher** gives the file when it opens a game folder and at Play (`GameRunner.shareGameData`). The output log has a line when the file went.
- **The iPad and iPhone app** with the ROM in its folder gives the file at each save sync (`syncGameData` in `Host.swift`): at start, and when the game loses or gets the focus. At the first start the game makes the file after the first sync, so the file goes at the next one. With no ROM, the app gets the file as the Apple TV does (since 2026-12-24), and it never gives one.
- **The Apple TV app** with no game data shows the data screen. It asks iCloud each 5 seconds, and it tells what is missing: no iCloud account on the Apple TV, or no game data in iCloud yet. When the file is there, the game starts. With game data in its folder, the app starts the game at once and asks iCloud one time for a file that differs. The game reads such a file at its next start.
- **A build with no CloudKit.** CloudKit ends a program that has no CloudKit entitlement. `GameCloud` checks the entitlement on the Mac, so an ad-hoc build and `swift test` do nothing with iCloud (`Outcome.noAccount`).

The builds from Xcode for our own devices use CloudKit's Development environment. A build for other people (TestFlight, ad hoc, Developer ID) uses the Production environment. Before such a build can give a file, the record types `GameFile` and `SaveFile` (the saves) must be in the Production schema: CloudKit Console, the container, Deploy Schema Changes. The two environments do not share data.

Test it on the Mac with no click. The launcher must be the team-signed build:

```bash
"launcher/build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher" --cloud-game-data put <file>
```

```bash
"launcher/build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher" --cloud-game-data get <file>
```

Each prints `copied`, `same`, `missing` or `noAccount`. Use `get` only with a file in a scratch folder. A `put` of another file than the real game data must be followed by a `put` of the real one.

## The game's files in the simulator

The simulator's app folder is on the Mac. Its path changes at each install:

```bash
xcrun simctl get_app_container <device> com.tenneytech.zelda3 data
```

The game's folder is `Library/Caches` in it. The simulator has no iCloud account, so for a test copy `zelda3_assets.dat` there by hand. A `zelda3.user.ini` and a `saves` folder go there too.

## Checked in the simulator (Apple TV 4K (4th generation) (at 1080p), tvOS 27.3)

2026-12-16, Debug build:

- The app starts with only `zelda3_assets.dat` in its folder. It writes `zelda3.ini` and makes `saves`. The intro shows on the whole 1920x1080 screen.
- With a Modern `zelda3.user.ini` and a `saves/save0.sav`, the game loads the save and shows the room in wide screen, with no bars.
- The log prints `iCloud: not available`: the simulator has no iCloud account.
- The iPad builds after the change to one target with two platforms: the simulator build and the device build succeed, and the iPad simulator shows the game on the whole screen. The device build still links CoreMotion; the tvOS build does not.

## Checked: the game data and iCloud (2026-12-16)

On the Mac, with the team-signed launcher and a real iCloud account (Development environment):

- `put` of the game data: `copied` the first time, then `same`.
- `get` to a file that was not there: `copied`, and the file is byte-equal to the game data. Again: `same`. `get` over a changed copy: `copied`, byte-equal again.
- The launcher by itself: iCloud had a changed copy, the launcher opened a scratch game folder with the real file for 15 seconds, and then iCloud had the real file.
- `swift test`: 57 tests pass. The new one runs `put` and `get` in a program with no entitlement: both give `noAccount`, and the program goes on. A test program that makes a `CKContainer` with no entitlement ends with a trap.
- Xcode signs the Mac launcher with `CloudDocuments` and `CloudKit`.

In the Apple TV simulator, with no game data in the app's folder:

- The data screen shows, with "This Apple TV is not signed in to iCloud."
- A test build that plays the answer "no game data", waits 12 seconds and then copies the file in: the screen shows "iCloud has no game data yet.", then the game starts and loads the save.

## Checked on a real Apple TV (2026-12-16)

An Apple TV 4K (AppleTV18,1, tvOS 27.2.1, over the network), a Release build:

- Xcode registered the Apple TV and made the profile "tvOS Team Provisioning Profile: com.tenneytech.zelda3". The app has the CloudKit entitlement.
- The app is 4.3 MB and holds no ROM and no game data: the program, `Assets.car`, `zelda3.ini`.
- The app got the game data from iCloud by itself, with the Apple TV's own iCloud account (Development environment). 30 seconds after the start `zelda3_assets.dat` was in `Library/Caches`, byte-equal to the Mac's file. The app wrote `zelda3.user.ini` with the Modern style.
- Two screenshots (3840x2160): the game fills the screen in wide screen with the HUD in the corners, at zoom 150 and at zoom 200. Between the start and the second screenshot the game was played: a new game, and Link got the lamp from the chest. So input reaches the game, and the game wrote `saves/sram.dat`. Which device gave the input (a controller or the Siri Remote) is not known.
- No crash log, and the process ran on.

## Checked: the saves (2026-12-16)

- The sync with CloudKit is checked on the Mac with a real iCloud account: `docs/icloud-saves.md`, "Checked: the saves in CloudKit".
- In the Apple TV simulator, which has no iCloud account, the Debug build prints `iCloud: not available` and the game loads its save. At the Home button the game writes `saves/save0.sav`, and the sync runs again.
- On the real Apple TV (2026-12-17), a Release build of `c5c174d`, installed over the old build: the app gave its 3 saves to iCloud at its first start, byte-equal, and the game showed with its autosave loaded. A save from later play that day went to iCloud with no new start, and the iPad Pro got it. Details: `docs/icloud-saves.md`, "Checked: the first sync of a real Apple TV".

## Checked: the icon (2026-12-16)

- The Apple TV simulator's home screen shows the icon. With the focus on it, the screen shows the Top Shelf picture.
- The game starts from the icon.
- The run of `make-icon.swift` leaves the Mac's and the iPad's icon files byte-equal.
- The iPad simulator build succeeds, and its app has the iPad icon only.

## Checked: the start from the home screen (2026-12-16)

- The first start from the home screen, after a new boot and an install, showed a blurred picture for as long as the game ran. The system's log shows the cause: the game began 138 ms before the app got its scene, so SDL2's window got no scene. Now `main` waits for the scene (`docs/ipad-build.md`, "The app's `main` waits for the scene").
- The late scene came once in 18 starts. It did not come again with a new boot, a new install, or all processors busy. So the wait is checked with a test build that calls it before the scene comes: one turn of the wait brings the scene, and the game shows.
- With the fix, the game shows at a start with `simctl launch` and at a start from the home screen. The iPad simulator shows the game too.

## Checked: the settings screen (2026-12-17)

In the Apple TV simulator, the Debug build. The simulator tool sends the remote's buttons and the arrow keys and Return, which tvOS takes as the remote's.

- Play/Pause shows the screen over the game: in the Modern style, in the Classic style, and with a menu of the game open.
- The arrows move the focus through the styles, the Done button and the groups, and a long page scrolls with the focus. Return on a group opens its page. The pages Modern, General, Graphics, Sound and Features show their rows with the help under the name.
- Return on a switch changes it: "Minimal HUD" went to Off, and the settings file had `MinimalHud = 0` after the close. Return on "Zoom out" shows its values on a page, and so does "MSU volume" (0 % to 100 % in steps of 5).
- Back goes one page back, and the focus is on the row that the player came from. Back on the first page closes the screen, and the app stays in front. Done closes it too.
- The Classic style from the start menu's entry: the game starts again in place in 4:3 with the classic HUD and plays, and Start opens the classic menu. Play/Pause then opens the screen, and the Modern style brings the wide picture back. The process was the same one through four such starts.
- The start menu's entry: the simulator sends no button that the game sees as held, so the test held the game's buttons with the debugger (`docs/ipad-build.md`, "The start menu's Settings entry"). Start opens the start menu with the "Settings" box in its title line, up puts the cursor on it, and A shows the settings screen.
- The simulator lists one game controller ("Gamepad", with an extended gamepad), and the remote's Play/Pause never shows on it. A test build with a log showed that the press comes as a `UIPress` there.

## Checked: Controller Buttons (2026-12-23)

In the Apple TV simulator, the Debug build. The simulator's own "Gamepad" never shows a press, so the test added a controller of SDL2's own with the debugger: `lldb -p <pid>`, `expr -- (int)SDL_JoystickAttachVirtual(1, 6, 15, 0)`, and then `SDL_JoystickSetVirtualButton` on it with a button's number (A 0, B 1, up 11) and 1 or 0. SDL2 forgets that controller when the game starts again in place.

- The page shows the controller's name and the 12 rows, and the text is easy to read on the row with the focus.
- A chosen row shows "Press a button…". Down, up and Return then do nothing. Back ends the wait, and the page stays.
- With A down when the row is chosen, the row still waits. The next press of A goes to the row, and the row that had A gets the old button. While A is down, Back, Return and down do nothing. After A is up, the arrows move the focus and Back leaves the page.
- The d-pad's up goes to a row, and the focus does not move.
- After the close, the settings file has the new order in `[GamepadMap]` `Controls`. Reset to Defaults brings the template's order back.

## Not checked

- On the real Apple TV: sound, the frame rate, and each input device by name (a controller, the Siri Remote). The screenshots do not show them.
- The settings screen on the real Apple TV: the real remote's Play/Pause (the micro gamepad path), the remote's touch surface in the lists, a controller's d-pad, A and B in the screen, and the wait for the button to come up. In Controller Buttons: a real controller, where one press comes to SDL2 and to tvOS together.
- The icon and the Top Shelf picture on the real Apple TV's home screen.
- What the app does when tvOS emptied its folder.
- On the real Apple TV: a save that comes from another device. The Apple TV only gave files.
- The Apple TV app's check for a file that differs, at a start with game data in its folder. The first download is checked on the real Apple TV.
- The iPad app's upload on a real iPad.
- A build that uses the Production environment.
