# Character sprites on every device

A character sprite (a `.zspr` file) gives Link another look. One switch keeps the player's sprites the same on the Mac, the iPad and the Apple TV, through the player's own iCloud. No app holds a sprite.

## For the player

1. On the Mac, open Settings in Zelda3 Launcher, section Character. Choose Add… and a `.zspr` file. Link has that look from the next start of the game.
2. Turn on Sync sprites with iCloud. A sprite is about 30 KB.
3. On the iPad or the Apple TV, open Settings and choose it in Link's Look. The game shows it at once.

- Each device keeps its own choice. "Link" is his own look.
- The switch is one for all devices. Off removes the sprites from iCloud, and each device keeps the ones it has.
- On the iPad, a `.zspr` file that the player puts in Zelda3/sprites with the Files app is in the list too, and it syncs to the other devices.

## The rules

- The sprites are the files in `sprites`, in the game's folder. `Add…` copies the file there, so the game still finds it after the player moved the original. The name keeps letters without accents, digits, spaces and `. _ ( ) -`: the ini and a record's name in CloudKit both limit it. The list and the sync leave a file with another name out.
- iCloud's copy is the zone `Sprites` of the private CloudKit database. The zone is the switch: with no zone, no device gives or takes a sprite.
- The sync is the one of the saves (`GameCloud.sync`): the newer file wins, a replaced one moves to `sprites/replaced`, and a removed file comes back from iCloud. Its records have the saves' type, `SaveFile`, so CloudKit's Production schema needs nothing new for it.
- On also takes in the sprite that the settings name in another folder.
- The Mac syncs when the launcher opens a game folder and when it comes to the front. The iPad and the Apple TV sync at start, when the game gets or loses the focus, and when the settings open.
- With a sprite file that is not there or that is broken, the game prints a line and Link keeps his own look. Before 2026-12-23 the game stopped.
- A save holds Link's colors. A save from a device with another sprite gets the colors of this device's sprite when it loads (`Palette_OnStateLoaded` in `src/load_gfx.c`).

## The code

`launcher/Sources/LauncherCore/CloudSprites.swift`: the folder and its names, `GameCloud.syncSprites`, `CloudSprites` (the switch and the text below it), and the choices of Link's look. The screens are `BasicSettingsView.swift` (Mac) and `Settings.swift` (iPad, Apple TV). In the game: `LoadLinkGraphics` in `src/main.c`, which runs again after the settings screen of the apps.

## Test it

- The logic: `swift test`, suite "Character sprites".
- The transfer, with the team-signed launcher, a scratch game folder and a zone of the test's own (never `Sprites`): `"launcher/build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher" --cloud-sprites on|off|look <game folder> <zone>`. End with `--cloud-forget <zone>`.

## Checked (2026-12-23)

- The real iCloud in a test zone, with two scratch folders as devices: on takes in a sprite from another folder, with an accent in its name; it arrives byte-equal on the other device; a sprite that the second device adds comes to the first; a newer file with the same name wins; a text file stays out; off empties the zone and leaves the files. The saves still sync with the shared code.
- The settings in the iPad and Apple TV simulators, with a sprite put in the folder by hand (the simulators have no iCloud account): the choice shows at once with the right colors, in the middle of the game and from the open start menu, and "Link" brings the first look back.
- Headless: a sprite with four saves, indoors, outdoors and with gloves; a missing file; classic stays equal (72 screenshots, RAM compare).

## Not checked

- The sync on a real iPad and Apple TV.

## Known limits

- A sprite cannot be removed from all devices one at a time. Turn the switch off, remove the file on each device, and turn the switch on.
- A sprite chosen while the file select shows can have the old colors there until the next visit.
- The Apple TV keeps the sprites in its cache folder, which tvOS can empty. They come again while the switch is on, and the choice stays (`docs/apple-tv-build.md`, "The settings last"). The start waits up to 10 seconds for the chosen sprite.
