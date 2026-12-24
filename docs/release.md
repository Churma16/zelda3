# Release checklist

How to publish a version on GitHub. The commands here are for version 0.1. Run them by hand, one part at a time. Everything up to part 5 stays on your Mac.

Set these once in the terminal. `REPO` is the public repo, for example `yourname/zelda3`.

```sh
V=0.1
REPO=<owner>/<name>
```

## 1. Bring the branch up to date

`release-prep` has the public README, the cleaned documents and the tests. Work in its own folder, so the main checkout stays as it is.

```sh
git worktree add ../zelda3-release release-prep
cd ../zelda3-release
git merge definitive
```

New lines in `docs/` can bring private notes back. Search for your name, your devices, local folders and mail addresses:

```sh
git grep -n -i -E '/Users/|~/(artifacts|code|brain|\.pi)|@[a-z0-9-]+\.(com|net|org)\b' -- . ':!third_party'
git grep -n -i "$(id -un)"
git grep -n 'SOUNDTRACK CREDIT\|<!-- VIDEO'
```

- The first search finds only the `~/code/zelda3` fallback in `GameInstall.swift` and `docs/one-app-build.md`, and this file.
- The second search must find nothing.
- The third search shows the two places in `README.md` that wait for the music pack's name, its maker and the link. Fill them, or remove the marks. The `VIDEO` mark waits for part 6. The other hits are in this file.

Then read `README.md` once more. New features and new test results belong in it.

The README shows `docs/images/launcher-styles.png`, which has no Triforce and no name of the game. `docs/images/launcher.jpg` is the launcher's window with both. Choose one, and delete the file that the README does not use.

## 2. Check the version

The number is in three places. All must say the same:

```sh
grep -A1 CFBundleShortVersionString launcher/Resources/Info.plist
grep MARKETING_VERSION ios/Zelda3.xcodeproj/project.pbxproj
grep '^Version' README.md
```

## 3. Run the checks

Put your ROM in this folder as `zelda3.sfc` first. Git ignores it.

```sh
tools/tests/run.sh
(cd launcher && swift test)
tools/ios/build-sdl2.sh iphonesimulator appletvsimulator
xcodebuild -project ios/Zelda3.xcodeproj -scheme Zelda3 -configuration Debug -destination 'generic/platform=iOS Simulator' -derivedDataPath build/ios/DerivedData build
xcodebuild -project ios/Zelda3.xcodeproj -scheme Zelda3 -configuration Debug -destination 'generic/platform=tvOS Simulator' -derivedDataPath build/ios/DerivedData build
```

`swift test` needs the full Xcode. Set `DEVELOPER_DIR` when the active tools are the Command Line Tools.

## 4. Build and package the Mac app

Remove an old `build/sdl2` first. Its SDL2 can still have the folder names of your Mac in it. The build then downloads the SDL2 source from its official release and checks its SHA-256.

```sh
rm -rf build/sdl2
launcher/build-app.sh --adhoc
mkdir -p build/release
ditto -c -k --keepParent "launcher/build/Zelda3 Launcher.app" build/release/Zelda3-Launcher-$V-macOS.zip
(cd build/release && shasum -a 256 *.zip | tee SHA256SUMS.txt)
```

Look inside the app before you give it to anyone:

```sh
app="launcher/build/Zelda3 Launcher.app"
find "$app" -type f
grep -r -l -a -E '/Users/|/private/tmp' "$app"
codesign -dv "$app"
```

- `find` lists six files: `Info.plist`, `CodeResources`, the program, `AppIcon.icns`, `LICENSE.txt` and `zelda3.ini`. There must be no `zelda3.sfc`, no `zelda3_assets.dat`, no `.sav` and no `embedded.provisionprofile`.
- `grep` prints nothing. Do not use `strings -a` for this: it leaves out the load commands and the symbol table.
- `codesign` says `Signature=adhoc` and `TeamIdentifier=not set`.

Then test it as a new player does. Unzip it in another folder and give it an empty data folder:

```sh
t=$(mktemp -d)
ditto -x -k build/release/Zelda3-Launcher-$V-macOS.zip "$t"
"$t/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher" --data-folder "$t/data"
```

### Which files can go on GitHub

| File | On GitHub? | Why |
| --- | --- | --- |
| The Mac app with the ad-hoc signature (`--adhoc`) | Yes | It has no account data in it. macOS blocks it at the first start (below). |
| The Mac app signed with Developer ID and notarized | Yes, and it is the better one | It opens with one normal question. It needs a paid Apple developer account. |
| The Mac app that `build-app.sh` makes with no option on a developer's Mac | **No** | It has a development signature. It runs only on the Macs in its profile, and the profile inside it can list your devices. |
| The iPhone, iPad, and Apple TV app | **No** | It runs only on devices in your Apple account, and its profile can list them. Other people build it themselves, or you use TestFlight. |
| `zelda3.sfc`, `zelda3_assets.dat`, music packs, `.zspr` sprites | **Never** | They are other people's work. |

### What a stranger sees with the ad-hoc app

1. macOS says that it cannot check the app for malicious software, and does not open it.
2. The player can use Apple's own way: System Settings, Privacy & Security, **Open Anyway** (<https://support.apple.com/102445>). Do not tell people to do anything else to get past this, such as terminal commands.
3. The app works, with one difference: no iCloud. Saves, sprites and music do not sync, because iCloud needs the entitlement of a developer account. The launcher says so in Settings.

### Developer ID and notarization (when you want it)

You need a "Developer ID Application" certificate and a stored `notarytool` login. Your developer name is then visible in the app's signature.

```sh
codesign --force --options runtime --timestamp --sign "Developer ID Application: <name> (<team>)" "$app"
ditto -c -k --keepParent "$app" build/release/Zelda3-Launcher-$V-macOS.zip
xcrun notarytool submit build/release/Zelda3-Launcher-$V-macOS.zip --keychain-profile <profile> --wait
xcrun stapler staple "$app"
ditto -c -k --keepParent "$app" build/release/Zelda3-Launcher-$V-macOS.zip
(cd build/release && shasum -a 256 *.zip | tee SHA256SUMS.txt)
spctl -a -vv "$app"
```

Nobody ran this part yet. `spctl` must say `accepted`. This app still has no iCloud: that also needs the CloudKit schema in the Production environment and a Developer ID profile. After this, change step 3 of "Install on the Mac" in `README.md`.

## 5. Make the public commit

The public branch starts at upstream's last commit, so upstream's whole history and its authors stay visible. Our work goes on top as one commit. The private branch and its messages stay on your Mac.

```sh
git worktree add ../zelda3-public -b public 45a149d
cd ../zelda3-public
export GIT_AUTHOR_NAME="<public name>" GIT_AUTHOR_EMAIL="<id>+<login>@users.noreply.github.com"
export GIT_COMMITTER_NAME="$GIT_AUTHOR_NAME" GIT_COMMITTER_EMAIL="$GIT_AUTHOR_EMAIL"
git merge --squash release-prep
git commit -m "Definitive Version $V: a Mac launcher, an iPhone, iPad, and Apple TV app, and optional modern features"
git diff --stat release-prep
git log -1 --format='%an <%ae>, %cn <%ce>%n%B'
```

- GitHub shows your noreply address under Settings, Emails. The four variables work only in this terminal window. Use the same window for the tag in part 6, because a tag also holds a name and an address.
- `git diff` prints nothing: the two branches hold the same files.
- For a later version, do the same `git merge --squash release-prep` on the branch `public`.

## 6. Publish

**From here on, other people can see and copy it.** You can delete a repo later, but not the copies.

Choose one. A fork shows "forked from snesrev/zelda3" at the top of the page, and it belongs to upstream's network of forks. A new repo stands alone, and the credit is then in the README and in the history.

```sh
gh repo fork snesrev/zelda3 --clone=false --fork-name <name>        # a fork
gh repo create $REPO --public --description "..."                   # or a new repo
```

### The video in the README

GitHub plays a video in a README only when GitHub itself holds the file. A video file in the repo shows as a link. `gh` uploads it with an issue. The file can have 10 MB at most with a free GitHub account, and 100 MB with a paid one.

```sh
gh repo edit $REPO --enable-issues
printf '![](%s)\n' release-video.mp4 > video-issue.md      # the video lies beside this file
gh issue create --repo $REPO --title "Release video $V" --body-file video-issue.md --attach release-video.mp4
gh issue view <number> --repo $REPO --json body --jq .body
```

The last command prints the link (`https://github.com/user-attachments/assets/...`). Put it in place of the `VIDEO` mark near the top of `README.md`, alone on its line with an empty line above and below. Make the public commit again (`git commit --amend`), then close the issue. Do not delete it.

Then push and tag:

```sh
git remote add public https://github.com/$REPO.git
git push public public:master
git tag -a v$V -m "Version $V"
git push public v$V
```

Push only these two. Never use `git push --all` or `--mirror`: they send the private branches.

Make the release:

```sh
gh release create v$V --repo $REPO --title "Version $V" --notes-file notes.md \
  ../zelda3-release/build/release/Zelda3-Launcher-$V-macOS.zip ../zelda3-release/build/release/SHA256SUMS.txt
```

The notes need five things: what is new, "bring your own ROM", the first start on macOS (the link to Apple's page), what is not tested, and the thanks to snesrev.

## 7. Look at it as a stranger

1. Open the page in a private window. Check the picture, the links and the credits.
2. Download the zip, compare its SHA-256 with `SHA256SUMS.txt`, and open the app.
3. Look at the Actions tab. Upstream's workflow builds each push to `master` on Linux and on a Mac, with warnings as errors. Nobody built this fork on Linux before the first push, so a red mark there is possible. A fork runs no workflow until you turn Actions on in that tab.
4. Check that Issues are on. A fork starts with Issues off (Settings, General).
