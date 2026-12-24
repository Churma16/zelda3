# Tests

These checks play the real game code with no window and no sound. A script presses the buttons, and
the headless runner (`tools/headless.c`) prints the game's state or saves pictures.

You need your own ROM, as for the game: `zelda3.sfc` in the root folder of the repo. The checks use
only the reference saves in `saves/ref`, which come from upstream.

Run them all:

```sh
tools/tests/run.sh
```

It builds the game and the runner, makes a scratch game folder in `build/tests`, and runs each check.
All of them take about a minute and a half on an Apple silicon Mac.

You can also run one check. Give it the scratch game folder, for example
`tools/tests/landing.py build/tests`. A second argument names another runner, so you can compare two
builds.

| Check | What it proves | Time |
| --- | --- | --- |
| `classic.sh` | With every modern feature off, the game is the original. 72 pictures equal the pictures of the upstream game, and the RAM equals the RAM of the original ROM, which runs beside the game. | 1 s |
| `rumble.py` | No controller rumble goes on after its cause: shakes that are cut off in the middle, menus, doors, moving walls, and random play from all 13 saves. | 8 s |
| `landing.py` | A landing gives the controller one tick, and nothing else gives that tick. Link jumps and hops off ledges at random, 360 walks. | 35 s |
| `doors.py` | With zoom out, the view does not jump at a door between dungeon rooms, and Link has control again within a second. 56 random walks through 14 dungeons. | 35 s |

The launcher has its own unit tests. They need no ROM: `cd launcher && swift test`.

## The pictures of the classic check

`classic.sha256` holds only checksums, not pictures. `upstream.sh` makes the file: it builds the
upstream game from this repo's history (commit `45a149d`), adds `upstream_runner.c` to it, and plays
the script in `classic_shots.sh`. Run it again only when you change that script, or after you merge a
newer upstream.

## Your own checks

`tools/headless.c` lists the options of the runner at its top: button scripts, pokes into the game's
RAM, pictures, a trace of Link and the camera, and the RAM compare. `common.py` writes the settings
of the launcher's Modern style and runs many plays at the same time.

`rumble.py` was first. Keep the same form: the game folder as the first argument, the runner as the
second, a line for each failure, and an exit code that is not 0 when something fails.
