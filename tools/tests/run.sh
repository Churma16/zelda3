#!/bin/sh
# Builds the game and the headless runner, makes a scratch game folder in build/tests and runs
# every check. Needs zelda3.sfc in the root folder of the repo.
#
# usage: tools/tests/run.sh
set -eu
cd "$(dirname "$0")/../.."
[ -f zelda3.sfc ] || { echo "Put your own ROM in $PWD as zelda3.sfc first."; exit 2; }
make
tools/headless.sh
game=build/tests
mkdir -p "$game/saves"
cp zelda3.ini zelda3.sfc zelda3_assets.dat "$game/"
cp -R saves/ref "$game/saves/"
failed=""
for check in classic.sh rumble.py landing.py doors.py seamless.py lockon.py horse.py maps.py; do
  echo "== $check"
  "tools/tests/$check" "$game" || failed="$failed $check"
done
[ -z "$failed" ] && echo "All checks passed." || { echo "FAILED:$failed"; exit 1; }
