# zelda3: Definitive Version

This is a fork of [snesrev/zelda3](https://github.com/snesrev/zelda3), the C port of the SNES game *A Link to the Past*. It adds a native Mac launcher, an app for the iPhone, the iPad, and the Apple TV, and a set of optional modern features. With every new feature off, the game plays exactly like the original.

![The launcher's Settings: Modern, Classic widescreen, Classic, or your own mix](docs/images/launcher-styles.png)

https://github.com/user-attachments/assets/054a38ed-222d-4b50-8dcd-a35621f9ffba

Version 0.1. It runs on macOS, iOS, iPadOS, and tvOS.

**You need your own ROM.** The ROM is not here, and the app has none of the game's levels, pictures, sounds, or dialogue in it. Please do not ask where to get one. See [What you need](#what-you-need).

This is an unofficial fan project. It has no connection with Nintendo, and Nintendo has not approved it.

> **Yes, this is vibe coded.** I also have 25 years of experience as a developer, and I built it with a solid TDD harness, which is included. The harness plays the real game with no window. It compares the pictures with the original game and the memory with your ROM's own code. [Run it yourself](#test-it), or [point your own agent at it](#extend-it-with-your-own-agent).

## Thank you, snesrev and everyone upstream

This fork exists only because of the work that others did first.

- **[snesrev](https://github.com/snesrev) and the [contributors of zelda3](https://github.com/snesrev/zelda3/graphs/contributors)** took the whole game apart and wrote it again in C, with every part of the original in it. They also built the check that runs the original machine code beside the C code and compares the RAM after each frame. Everything here stands on that. Widescreen, shaders, the 240 line mode, the sharp mode 7 map, MSU-1 music, item switching on L and R, and many fixes for the original game's bugs also come from them.
- **[LakeSnes](https://github.com/elzo-d/LakeSnes) by elzo-d**: the picture and sound chips (PPU and DSP) of the SNES.
- **spannerism's Zelda 3 JP disassembly**, and the other disassemblies that gave names to the game's functions and variables. Upstream thanks them, and so do we.
- **[SDL2](https://www.libsdl.org/)**, **[Opus](https://opus-codec.org/)**, **[stb](https://github.com/nothings/stb)**, and gl_core, which the game uses.
- **The sprite artists** of the [sprites-gfx collection](https://snesrev.github.io/sprites-gfx/), for the looks that Link can wear.
<!-- SOUNDTRACK CREDIT: add a line here with the pack's exact name, its maker, and the link. Also fill the mark under "Features". -->
- **ZeldaAlttPSNESRecomp**, another project, showed that the overworld can be one space. We studied the idea and wrote our own code.
- **[Waterdish](https://github.com/Waterdish/zelda3-android)** for the Android port, and **[Sam Yost (@samyost1)](https://github.com/samyost1)** for the dual-screen mod ([samyost1/zelda3-android](https://github.com/samyost1/zelda3-android)). The Android app and the QoL ideas it borrows from those ports are credited to them.

If you like this fork, please give [the original](https://github.com/snesrev/zelda3) a star too. Its Discord server is https://discord.gg/AJJbJAzNNJ. Please report bugs of this fork here, not there.

## Features

The launcher has three styles. **Modern** turns the features on, except a few choices such as "Show all secrets on the map". **Classic widescreen** is the original game on a wide screen. **Classic** is the original game in 4:3. You can also turn each feature on or off by itself.

**The screen**

- Widescreen with a camera that never shows black sides outdoors, and the hearts and counters in the corners.
- Zoom out, up to twice as much of the world, outdoors and indoors. You can change it while you play.
- A seamless overworld: Link walks from one area to the next with no stop. Doors between dungeon rooms do not stop the game either, when zoom out is on.
- A HUD that hides until something on it changes.

**Maps and menus**

- Sharp, detailed maps of the world and of each dungeon floor, with your trail, pins with notes, and the secrets you found.
- A start menu, a file select screen, and an item bar in the same sharp style.
- Fast travel from the map with the flute's bird, also in the Dark World.

**Play**

- Lock-on, a short jump, and a jump attack.
- Rhiannon, a horse that Link can call once he has the Master Sword. She gallops, leaps low fences, and charges.
- A gem that pulses near secrets you have not found.
- Controller vibration for hits, sword swings, landings, explosions, and doors.

**Your devices**

- On-screen controls for the iPhone and the iPad: a D-pad and all the buttons show over the game, so you need no controller.
- The game data, the saves, the character sprites, and your own music pack can go between your Mac, iPhone, iPad, and Apple TV through your own iCloud. Then only one device needs the ROM. This needs a build signed with an Apple developer account ([why](docs/icloud-saves.md)).
- Orchestral music: the game can play an MSU-1 music pack in place of its own music. The pack is not part of this project or of its downloads. You bring your own.
  <!-- SOUNDTRACK CREDIT: name the pack here and link to it. -->
- A small local web page with the game's state, for a second screen or a stream. It is off by default, and only your own computer can read it.

Each feature, its key, and its limits are in [docs/modern-features.md](docs/modern-features.md).

## What you need

- Your own copy of the US version of the game as a file (`.sfc` or `.smc`). Its SHA-1 is `6D4F10A8B10E10DBE624CB23CF03B88BB8252973`. The launcher checks it.
- For the Mac app: macOS 15 or later. For the iPhone, the iPad, and the Apple TV: iOS 27, iPadOS 27, or tvOS 27, and a Mac with Xcode 27 to build the app.

The game reads its levels, pictures, and sounds out of your file once and keeps them on your device. After that it does not need the file.

## Install on the Mac

1. Download the zip from the Releases page and open it.
2. Move `Zelda3 Launcher.app` to your Applications folder and open it.
3. macOS blocks the app, because this version is not notarized by Apple. If you trust this project, follow [Apple's steps](https://support.apple.com/102445): open System Settings, Privacy & Security, scroll down, and click **Open Anyway**. If you do not want to do that, build the app yourself (below).
4. Click **Set Up**, choose your ROM, and click **Play**.

The app keeps the game's files, your settings, and your saves in `~/Library/Application Support/Zelda3`.

## Build it yourself

### Set up Xcode

We build with Xcode 27.3, the newest release in December 2026. It needs macOS Tahoe 26.6 or later ([Apple's table](https://developer.apple.com/support/xcode/)). Get it from the Mac App Store, open it once, and then run:

```sh
sudo xcode-select -s /Applications/Xcode.app
sudo xcodebuild -runFirstLaunch
```

The Command Line Tools alone are not enough. The scripts download the SDL2 source from its official release and check it.

### The Mac app

```sh
git clone https://github.com/codercotton/zelda3.git
cd zelda3
launcher/build-app.sh --adhoc
open "launcher/build/Zelda3 Launcher.app"
```

To install it, copy `Zelda3 Launcher.app` to your Applications folder. A build with `--adhoc` runs on the Mac that built it and has no iCloud.

### The iPhone, iPad, and Apple TV app

One Xcode project builds all three. A simulator needs no Apple account:

1. Get the simulators, if Xcode does not have them yet, and build SDL2:

   ```sh
   xcodebuild -downloadPlatform iOS
   xcodebuild -downloadPlatform tvOS
   tools/ios/build-sdl2.sh iphonesimulator appletvsimulator
   open ios/Zelda3.xcodeproj
   ```

2. In Xcode, choose the scheme Zelda3 and a simulator, and click Run. The app asks for the game data.
3. Give the iPhone or iPad simulator your ROM, and run the app again:

   ```sh
   cp zelda3.sfc "$(xcrun simctl get_app_container booted com.tenneytech.zelda3 data)/Documents/"
   ```

To install it on your own iPhone, iPad, or Apple TV:

1. You need a paid Apple developer account, because the app uses iCloud.
2. Put your own team, bundle ID, and iCloud container in the project. [docs/ipad-build.md](docs/ipad-build.md#your-own-apple-account) lists the places.
3. Build SDL2 for real devices: `tools/ios/build-sdl2.sh iphoneos appletvos`.
4. Connect the device and turn on Developer Mode on it (Settings, Privacy & Security).
5. In Xcode, choose the device and click Run.
6. On an iPhone or iPad, tap **Choose ROM…** and pick your ROM. The picker shows what the Files app shows: the device, iCloud Drive, and other cloud folders. No Mac app is needed for this. The Apple TV gets the game data from your iCloud, after a Mac build with your team or an iPhone or iPad put it there.

The commands to do this with no Xcode window are in [docs/ipad-build.md](docs/ipad-build.md) and [docs/apple-tv-build.md](docs/apple-tv-build.md).

You can play with a keyboard, a controller, or the on-screen buttons. The on-screen buttons show by themselves on an iPhone with no controller. On an iPad you turn them on: touch the screen, tap the gear, and set **On-Screen Controls**.

### Only the game, with no launcher

You need SDL2 (`brew install sdl2`). Put your ROM in this folder as `zelda3.sfc` first.

```sh
make
./zelda3
```

### Windows, Linux, and Nintendo Switch

Upstream's steps are in [BUILDING.md](BUILDING.md).

### Android

This fork builds an Android app in `android/`, with the modern features and
on-screen controls. See [android/README.md](android/README.md).

## What we tested

| System | State |
| --- | --- |
| macOS, Apple silicon | We play and test here. |
| macOS, Intel | The app has an Intel part. Nobody tried it on an Intel Mac. |
| iPad Pro, Apple TV 4K | The game runs on real devices, with some checks still open. |
| iPhone | New in this version. The game plays with the on-screen controls in the simulators of the iPhone 18 Pro and the iPhone Duo. One real iPhone got the game data and the saves from iCloud and ran the game, in a short test. Known problem: the game can be silent after you open the app. To bring the sound back, change a setting and close Settings. |
| Windows, Linux, Nintendo Switch | Upstream supports them. Nobody built or tested this fork there. |

## Controls

These are the default keys. You can change the keys and the controller buttons in the launcher, under Settings, Advanced.

| Button | Key | Button | Key |
| --- | --- | --- | --- |
| D-pad | Arrow keys | A | X |
| Start | Return | B | Z |
| Select | Right Shift | X | S |
| L | C | Y | A |
| R | V | | |

With the Modern style:

| Do this | To get this |
| --- | --- |
| Hold R | The item bar. Release R to take the item. |
| Hold L | Lock on to an enemy. |
| A, with nothing in front of Link | Jump. B in the air is the jump attack. |
| X | The map. With an item on X, Select opens it. |
| Select + L or R, or Cmd - and Cmd = | Zoom out and in. |
| Start | The menu, with "Save and quit". |

More keys:

| Key | What it does |
| --- | --- |
| Shift+F1 to Shift+F10 | Save a snapshot |
| F1 to F10 | Load a snapshot |
| P | Pause |
| Tab | Fast forward |
| Option+Return | Full screen on or off |
| Ctrl+R | Reset |

The rest is in the `[KeyMap]` part of `zelda3.ini`.

## Test it

`tools/tests/run.sh` builds the game and plays it with no window. It compares 72 pictures with the upstream game, compares the RAM with your ROM's own code, and checks rumble, landings, dungeon doors, the seamless overworld, the lock-on, the horse, and the maps. It needs your ROM and takes about a minute and a half. See [tools/tests/README.md](tools/tests/README.md).

The launcher's own tests need no ROM: `cd launcher && swift test`.

## Extend it with your own agent

The repo is ready for coding agents. [CLAUDE.md](CLAUDE.md) tells an agent how the code is made, which rules it must keep, and how to build and test. `AGENTS.md` is a link to the same file, so Claude Code, Codex, Cursor, and other agents that read either name find it.

1. Fork this repo, clone your fork, and put your ROM in it as `zelda3.sfc`. Git ignores the ROM and the game data, so they stay on your computer.
2. Run `tools/tests/run.sh` once. It must end with "All checks passed." before you change anything.
3. Start your agent in the folder and ask for one feature. For example:

   > Read CLAUDE.md. Add a setting that makes Link's boomerang fly farther. Put it behind its own key in `zelda3.ini`, off by default, and add it to the launcher. Write a check first that plays the game with `tools/headless.c` and fails. Then write the code until the check passes. Run `tools/tests/run.sh` and the launcher's tests at the end.

4. Let the agent see the game. The headless runner takes a list of button presses, saves pictures, and prints Link's place and any byte of the game's memory. The top of [tools/headless.c](tools/headless.c) lists its options.
5. Play it yourself before you keep it. The checks do not tell you if a feature is fun.

Keep these rules, and tell your agent to keep them:

- A new feature has its own key and is off by default. With every feature off, the game must stay equal to the original, and `tools/tests/classic.sh` must pass.
- Never commit the ROM, `zelda3_assets.dat`, or other people's music and sprites.
- Run the tests in a copy of the game folder, as `tools/tests/run.sh` does, so they never touch your saves.

[docs/modern-tracker.md](docs/modern-tracker.md) has each feature, how it works, and how it was checked. [tools/tests/README.md](tools/tests/README.md) shows how to write your own check.

## License

MIT, as upstream: see [LICENSE.txt](LICENSE.txt). It covers the code here. It does not cover the original game, which belongs to Nintendo. *The Legend of Zelda* and *A Link to the Past* are names of Nintendo.
