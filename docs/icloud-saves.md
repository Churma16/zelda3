# The saves in iCloud

The Mac app and the iPad app keep the game's saves the same through iCloud Drive. The Apple TV app cannot read iCloud Drive. So the saves have a second copy in iCloud, in CloudKit, and each app syncs with that copy too ("The Apple TV: the saves in CloudKit"). The player sets nothing up. Each device must be signed in to the same Apple account, with iCloud Drive on for the Mac and the iPad.

## What syncs

- `saves/sram.dat`: the game's own three save files.
- `saves/save<n>.sav`: the save states. Slot 0 is the autosave.
- `saves/modern-slot<n>.dat`: the Modern data of each save file.

Backups (`sram.bak`, files with `backup` in the name), `saves/ref` and the settings do not sync.

## Where

Both apps use the iCloud container `iCloud.com.tenneytech.zelda3`. The same container also has the game data for the Apple TV app and the second copy of the saves, in CloudKit and not in iCloud Drive (`docs/apple-tv-build.md`). Its `Documents/saves` folder shows in iCloud Drive as Zelda3, then saves. On the Mac it is `~/Library/Mobile Documents/iCloud~com~tenneytech~zelda3/Documents/saves`.

The game does not read or write that folder. An app copies files between that folder and the game's own `saves` folder at set moments (`SaveSync` in `launcher/Sources/LauncherCore/SaveSync.swift`).

## The rule

For each save file:

1. A file that only one side has is copied to the other side.
2. When both sides have it, the newer one (by its modification time) replaces the older one. A copy keeps the time of its source.
3. Before a file in the game's `saves` folder is replaced, the old one moves to `saves/replaced/<name>`. One old file for each name is kept.
4. A newer file with the same content only gives its time to the older one.
5. A removed file comes back from the other side. To remove a save for good, remove it in the game's folder on each device, in the iCloud folder and in CloudKit ("Known limits").

The sync with CloudKit uses the same rule on the same `saves` folder.

So the device that saved last wins, for each file. When two devices play at the same time, the one that saves last replaces the other's file. The replaced file is in `saves/replaced` on the device that took the newer file.

Dates within 1 second count as the same date, because a copy does not always keep all of a date.

## When

Each sync is a whole sync (`SaveSync.runAll`): iCloud Drive, then CloudKit, then iCloud Drive once more when CloudKit brought a file.

The Mac launcher (`GameRunner`):

- When it opens a game folder, and then at each news from iCloud while no game runs (`keepSynced`). So the saves are on the Mac before the player clicks Play.
- Before it starts the game. Play waits at most 30 seconds, and the launcher shows "Getting your saves from iCloud…". A game that starts with an old save puts that save over the newer one when it ends.
- When the game ends.
- The iCloud row in the Game pane and the output log show the result.
- A `--snapshot` run does not sync.

The iPad app (`Host_SyncSaves` in `ios/Zelda3/Host.swift`, called from `main.c` and `SceneDelegate.m`):

- At start, before the game reads its files. It waits at most 10 seconds.
- When the game loses the focus, after the game's autosave. That is before the background. A window of another app over the game takes only the focus.
- When the game gets the focus back, and at each news from iCloud.
- When a sync brought a newer save, the game loads its saves again at once (`Zelda3_Autosave(true)` in `src/main.c`: the battery save, and slot 0 with `Autosave = 1`).

The Apple TV app (the same `Host_SyncSaves`):

- At start, before the game reads its files. It waits at most 10 seconds.
- When the game loses the focus, after the game's autosave: the Home button, or another app.
- When the game gets the focus back.

A save took 4 to 6 seconds from one device to the other in the tests of 2026-12-15, with both apps open and both devices online. A device whose app is not open gets the save when the app starts.

## What iCloud Drive needs from the app

The first test on two devices found these. Each one made a save late, double or wrong.

- **A watch.** iCloud tells a device of a new or changed file only while an `NSMetadataQuery` watches the folder. Without one, a save stayed unseen for minutes. `SaveSync.watchCloud` starts the query, and each app keeps it while it runs. Each news starts a sync. News that comes during a sync starts one more, because the sync can be past the file that the news is about.
- **A request for the new version.** A device keeps its old copy of a file, with the old date, while the new version waits in iCloud. The file's download status is then not `current`. iPadOS gets the new version only when the app asks, and the Mac waited for more than 5 minutes. `SaveSync.run` first asks for each such file (`startDownloadingUbiquitousItem`, then a coordinated read).
- **A write into the file that is there.** When a copy removes the file and makes a new one, iCloud takes them for two files and keeps both, the second as `save0 2.sav`. So a copy writes the new content into the file.
- **A read inside the file coordinator.** Outside it, a file from iCloud can have its new date and still its old content. The same-content check of rule 4 runs inside the coordinated read.
- **An answer to conflict versions.** When two devices change a file before one has the other's change, iCloud keeps one version as the file and the others as conflict versions (`NSFileVersion`). `SaveSync` makes the newest version the file and removes the others.

## The Apple TV: the saves in CloudKit

A tvOS app cannot read iCloud Drive, and tvOS can empty the game's folder while the app does not run. So the saves have a second copy in iCloud that the Apple TV app can read. The Mac and the iPad keep iCloud Drive.

- **Where.** The player's private CloudKit database of the container `iCloud.com.tenneytech.zelda3`, in the zone `Saves`. Each save file is one record. The record's name is the file's name and its type is `SaveFile`. It has the file (`file`, an asset) and the file's date (`modified`).
- **The code.** `GameCloud.syncSaves` in `launcher/Sources/LauncherCore/GameCloud.swift`. It asks for the zone's records with their dates only. That is the zone's list of changes from the start, which needs no query index. It makes the plan from the dates (`SaveSync.plan`), gets the files that are newer in iCloud, and gives the files that are newer here. The rule and the `saves/replaced` folder are the ones of the sync with iCloud Drive (`SaveSync.newer`, `SaveSync.makesRoom`).
- **A whole sync** is `SaveSync.runAll`. Every app calls it at the moments in "When". One whole sync runs at a time. A part that fails does not hide the other part: the files that the other part brought still load, and the Mac's iCloud row and the iPad's console show the problem.
- **Which device does what.** The Apple TV has CloudKit only. The Mac and the iPad have both copies, so each of them carries a save from one copy to the other. A save from the Apple TV comes to an iPad with an older build through the Mac, and the other way.
- **Two devices at the same moment.** A device gives a file only while the record is still the one from its list. When another device changed the record in that time, the record stays, and the next sync compares again.
- **Limits of time.** A CloudKit request ends after 15 seconds with no data, and after 60 seconds in all. A slow iCloud must not keep the later syncs waiting.
- **No news.** CloudKit has no watch here, as the folder in iCloud Drive has. An app asks CloudKit only at a whole sync.
- **A build with no CloudKit** (an ad-hoc build of the Mac app, `swift test`) does not ask CloudKit: `GameCloud.syncSaves` gives nil.
- **Builds for other people** need the record type `SaveFile` in CloudKit's Production schema, as `GameFile` (`docs/apple-tv-build.md`).
- **A device with saves from before its first sync.** The rule holds then too: the newer file wins. An Apple TV that was played on before it had the sync has newer saves than iCloud, and its files then replace the player's files on every device. The player chooses which saves win. Copy the saves of both sides off first: the device's with `devicectl device copy from`, and iCloud's with `--cloud-saves <new empty folder> Saves`, which only gets files.
  - iCloud's saves win: remove the app from that Apple TV first (`xcrun devicectl device uninstall app --device <UDID> com.tenneytech.zelda3`). Its saves go with it, and the new install gets the player's saves from iCloud.
  - The device's saves win: install over the old build. The device gives its files at the first start.

## The builds

iCloud needs the iCloud entitlement. The entitlement needs a signature of the developer team (U395FEYK68) with a provisioning profile.

- iPad: `ios/Zelda3.entitlements`. Xcode signs the app (app ID `com.tenneytech.zelda3`).
- Mac: `launcher/Resources/Zelda3Launcher.entitlements`. `launcher/build-app.sh` builds the app and then lets Xcode sign it. `launcher/Zelda3Launcher.xcodeproj` has one target with one step, which copies the app that the script made. Xcode adds the profile and the signature (app ID `com.tenneytech.zelda3-launcher`). The script runs `clean build`, because Xcode does not sign again when only the copy step has new work.
- Apple TV: `ios/Zelda3TV.entitlements`, CloudKit only.
- `launcher/build-app.sh --adhoc`, or a Mac with no "Apple Development" identity, gives an app with an ad-hoc signature. That app runs and does not sync. Its iCloud row says "Not available" after a game.

Both `Info.plist` files have `NSUbiquitousContainers`, so the folder shows in iCloud Drive. iOS reads a change to that key only with a new `CFBundleVersion`.

## Test it

- The logic: `swift test` (suite "Save sync") runs `SaveSync.run` on two temporary folders, the plan for CloudKit on dates, and the order of a whole sync with parts of the test's own.
- CloudKit, with no click and in a zone of the test's own. The launcher must be the team-signed build. Two scratch folders are two devices.
  1. `"launcher/build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher" --cloud-saves <folder> <zone>` syncs a scratch folder of saves with a zone, and prints the names that changed in the folder. Use a zone name of your own, as `Zelda3Test`. The players' zone is `Saves`: never sync it with a folder that has other files than the player's saves.
  2. `--cloud-forget <zone>` removes the zone. Do this at the end of the test.
- The Mac, with no click and away from the real saves:
  1. Copy the app out of the repo, and set a scratch folder up: `--data-folder <path> --setup-with-rom <rom>`.
  2. In the scratch `zelda3.user.ini`, set `Autosave = 0`, `Fullscreen = 0` and `WindowScale = 1`.
  3. Start the game with `--data-folder <path> --play`. End the game with a signal to the game's process (the launcher's child).
  4. Use slot numbers that the player does not use (`save7.sav` to `save9.sav`). Put a file in the scratch `saves` folder or in the iCloud folder, start or end the game, and look at the other folder.
  5. Remove the test files from the iCloud folder at once, before another device takes them. A device that took them gives them back.
- The iPad: the app prints `iCloud: saves synced, <n> newer here` or `iCloud: not available` to its console (`xcrun devicectl device process launch --device <UDID> --console com.tenneytech.zelda3`). The game prints `*** Saving slot 0` and `*** Loading slot 0` there. When the console process ends, the app on the iPad ends too.
- The two devices together. This test uses the player's real autosave, because `devicectl` cannot remove a file on the iPad: a test file in the iPad's `saves` folder stays, and it comes back to iCloud after each removal there.
  1. Copy the iPad's `Documents/saves/save0.sav` off first (`devicectl device copy from`).
  2. Leave the game on the iPad in its save menu. Then a test game on the Mac changes nothing in its few seconds.
  3. Mac to iPad: start the Mac game from a scratch folder with `Autosave = 1` and `--play`, wait for `"in_game":true` from `http://127.0.0.1:48151/state`, and end the game with a signal. The iPad's console prints `1 newer here` and `*** Loading slot 0`.
  4. iPad to Mac: start another app on the iPad (`devicectl device process launch --device <UDID> com.apple.Preferences`). The console prints `*** Saving slot 0`, and the save comes to the scratch folder of the open Mac launcher.
- Stop a test game that did not load the player's save with `kill -9`. A normal end writes its autosave, and that autosave goes to every device.
- The state of iCloud on the Mac: `brctl status iCloud.com.tenneytech.zelda3`, and `brctl monitor -S docs iCloud.com.tenneytech.zelda3` for the files. A file's `URLResourceValues` tell if it is current (`ubiquitousItemDownloadingStatus`) and if it has conflict versions (`ubiquitousItemHasUnresolvedConflicts`). `FileManager.evictUbiquitousItem(at:)` takes a file off the Mac for a test.

## Checked (2026-12-15)

- `swift test`: 54 tests pass, 7 of them for the sync.
- The signed Mac app with a scratch game folder: `save9.sav` goes to the iCloud folder before Play, with its time. A `save7.sav` written while the game runs goes there when the game ends. A newer `save9.sav` and a new `save8.sav` in the iCloud folder come to the game folder before Play, and the old `save9.sav` is in `saves/replaced`.
- The Game pane shows the iCloud row (`--snapshot`). A snapshot run does not sync: a newer file in the scratch folder stayed out of iCloud for 4 minutes.
- The signed iPad build has the entitlement and installs on the iPad Pro. In the simulator, which has no iCloud account, the app prints `iCloud: not available` and the game runs.
- The iPad Pro (iPad17,2) and the Mac together, with the last builds. The game on the iPad was in its save menu, and the Mac used a scratch game folder.
  - Mac to iPad, 4 runs: the iPad took the Mac game's autosave and loaded it after 6, 4, 5 and 5 seconds. The iPad's file was byte-equal to the Mac's, and the iPad's old file was in its `saves/replaced`.
  - iPad to Mac, 3 runs: the game saved when another app took the focus, and the save was in the Mac's scratch folder after 6, 4 and 5 seconds.
  - A save that waited in iCloud: the Mac kept the old copy for more than 5 minutes. A launcher with the request for the new version had the save 2 seconds after it opened.
  - Play with saves that were not on the Mac (`evictUbiquitousItem`) and an empty scratch folder: the saves came in about 4 seconds, then the game started with the save loaded.
  - A conflict that iCloud held, with the iPad's version as the file and the Mac's as a conflict version: gone after the launcher opened, and the newer version stayed.
  - The Mac game ended, and the iPad saved 3 seconds later: after 9 seconds the Mac had the iPad's save, and the Mac game's save was in `saves/replaced`.

## Checked: the saves in CloudKit (2026-12-16)

- `swift test`: 64 tests pass. 6 are new: the plan, the order of a whole sync, a part that fails, a device with no iCloud, and a build with no CloudKit.
- The team-signed Mac launcher with a real iCloud account (Development environment), the zone `Zelda3Test`, and two scratch folders A and B:
  - The first sync of A, with no zone yet: it makes the zone and gives A's two saves. A file that is no save stays out.
  - B, empty: it gets both files, byte-equal, with their dates. A second sync of each folder changes nothing.
  - A newer `save7.sav` and a new `save8.sav` in B: A takes both, and A's old `save7.sav` is in `saves/replaced`.
  - The same content with a newer date in A: B's file stays, it gets the date, and B has no `replaced` folder.
  - A file of 557 KB (a copy of a real save state, as `save9.sav`): byte-equal in B, with its date.
  - A sync with nothing to do takes 0.3 seconds.
  - A and B change `save8.sav` and sync at the same moment, 3 times: no error. After one more sync of each, both have the newer file each time.
  - After `--cloud-forget`, an empty folder gets nothing, and B gives its 4 files again. The test's zone is removed at the end.
- The launcher's own sync, with a scratch game folder (`--folder`) and no game: its `saves` got the 3 saves from iCloud Drive, and the zone `Saves` got them from there. A new folder then got the 3 files from the zone, byte-equal to the files in iCloud Drive.
- The simulators have no iCloud account. The Apple TV simulator: the app prints `iCloud: not available` and the game shows. At the Home button the game saves slot 0, and the sync runs. The iPad simulator: the same line, and the game shows on the whole screen.

## Checked: the first sync of a real Apple TV (2026-12-17)

The Apple TV had saves that were newer than iCloud's.

- The new build went over the old build, and the Apple TV's saves stayed in its folder.
- 30 seconds after the start, the zone `Saves` held the Apple TV's 3 files, byte-equal, with their dates. The Apple TV's folder was the same as before, with no `replaced` folder. `sram.bak` stayed out.
- The game showed with its autosave loaded.
- A save from later play went to the zone with no new start, byte-equal.

## Checked: a real iPad Pro with the saves in CloudKit (2026-12-17)

- The install left the saves, the settings, the ROM and the game data in `Documents`.
- 30 seconds after the first start, the iPad's `saves` had the Apple TV's 3 files from the zone, byte-equal, with their dates. The iPad's 3 old files were in `saves/replaced`.
- The iPad carried the files on: one minute after the start, the Mac's folder in iCloud Drive had the 3 files, byte-equal to the zone's.

## Not checked

- On the real Apple TV: a save that comes from another device.
- A save that the iPad gives to the zone. The iPad only got files.
- A CloudKit request on a device with no network: how soon it ends.
- An Apple TV whose folder tvOS emptied.
- A real click on Play in the launcher. The tests used `--play`.
- The player's real `saves` folder on the Mac. Every Mac test used a scratch folder.
- News that comes during a sync. Only the autosave changed in the tests on two devices.
- A conflict version on the iPad. In the test with two saves 3 seconds apart, a check each second on the Mac saw no conflict version.
- A Mac or an iPad with no network.

## Known limits

- A device takes a save only while its app runs.
- The Apple TV takes a save only at its start and when the game gets the focus back. It does not load a newer save while the player plays.
- A save in CloudKit shows in no folder. To remove one for good, remove it on each device and in the iCloud folder, then run `--cloud-forget Saves`: each device then gives the saves that it still has.
- The iPad game loads a newer autosave at once, also while the player plays. A Mac game that ends at that time takes the iPad's game to the Mac's save. The iPad's last own save is in `saves/replaced`.
- Two saves in the same second on two devices: each device keeps its own file until the next save. One test did this.
- Two devices that each make a file with a new name before one has the other's: iCloud keeps both, the second as `<name> 2`, and the sync does not read the second one. No test did this with two devices.
