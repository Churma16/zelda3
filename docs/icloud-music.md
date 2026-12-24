# Orchestral music on every device

One switch, Orchestral Music, plays the recorded tracks of an MSU-1 music pack in place of the game's own music. The tracks come from the player's own iCloud. No app holds or downloads a pack: a pack is other people's music.

## For the player

1. On the Mac, put the files of the pack in the game folder (`msu/alttp_msu-1.pcm`, and so on), as before.
2. In Zelda3 Launcher, open Settings and turn on Orchestral music. Then turn on Share with iPad and Apple TV. The line below the switch names the size: a pack uses that much of the iCloud storage. Keep the launcher open until the line says that the tracks are in your iCloud.
3. On the iPad or the Apple TV, open Settings and turn on Orchestral Music. The tracks download while you play.

Until a track is there, the game plays its own music. A track that arrives plays from the next change of the music, for example at a door.

- Off keeps the downloaded tracks, so on again needs no download.
- Sharing off removes the tracks from iCloud. The devices keep what they have.

## The rules

- The pack in iCloud is the zone `Music` of the private CloudKit database: one `MusicFile` record for each file (the file, its size and its date), and one `MusicPack` record with the value of `EnableMSU`. That record goes last, so half a first upload is no pack.
- A file with the same size and date (to the second) does not go again, in both directions. So a stopped transfer goes on where it was: at the next open of the settings screen, and on the iPad and the Apple TV also at the next start of the app and when the game gets the focus.
- A device whose folder has tracks of the player's own gets nothing from iCloud, and no file there changes. A file from iCloud carries the mark "not in the backup", which tells the two apart. On the Apple TV every file is from iCloud.
- Other devices follow the pack: a changed track comes again, and a track that left the pack goes.
- On sets `EnableMSU` to the pack's form (`true`, `deluxe`, `opuz` or `deluxe-opuz`) and `AudioFreq` to the rate of its files: 44100 for PCM, 48000 for Opus. Off sets only `EnableMSU`.

## The code

`launcher/Sources/LauncherCore/CloudMusic.swift`: `MusicFiles` (the files on this device), `GameCloud.putMusic` and `getMusic` (the transfer), and `CloudMusic` (the two switches and the text below them). The screens are `BasicSettingsView.swift` (Mac) and `Settings.swift` (iPad, Apple TV). `hostSyncSaves` in `Host.swift` calls `CloudMusic.update` while the switch is on.

## Test it

- The logic: `swift test`, suite "Custom music".
- The transfer, with the team-signed launcher, a scratch game folder and a zone of the test's own (never `Music`, which is the player's): `"launcher/build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher" --cloud-music on|off|share|unshare|look <game folder> <zone>` does what the switch does and prints the text below it. End with `--cloud-forget <zone>`.

## Checked (2026-12-23)

- The real iCloud in a test zone, with scratch folders as devices and tracks of 1 to 3 MB: the tracks arrive byte-equal and the settings change; a changed track is followed, and so is a removed one; a folder with a track of its own gets nothing and keeps its file; sharing off empties the zone. A file of 60 MB went and came back byte-equal with the build before the switch.
- The iPad simulator has no iCloud account, so a scratch build took the tracks from a folder with 3 seconds for each. The switch turned on and showed "Downloading track 1 of 8…". The app was stopped before the first track was there. After a new start all 8 tracks came with no touch, byte-equal, while the game ran.
- The switch on the Mac (snapshot), in the iPad simulator and in the Apple TV simulator.

## Not checked

- A download on a real iPad or Apple TV, and a whole pack (one can be over 400 MB).

## Known limits

- After a change to the pack on the Mac, turn sharing off and on again to send it. All tracks then go again.
- The Apple TV keeps the tracks in its cache folder, which tvOS can empty. They come again while the switch is on. The switch stays as it was (`docs/apple-tv-build.md`, "The settings last").
- Builds for other people need the record types `MusicFile` and `MusicPack` in CloudKit's Production schema (tracker, L-15).
