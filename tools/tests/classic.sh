#!/bin/sh
# The classic check: with every modern feature off, the game must be the original.
# 1. 72 pictures must equal the pictures of the upstream game (classic.sha256).
# 2. The RAM must equal the RAM of the original ROM, which runs beside the game, on 3 saves.
#
# usage: tools/tests/classic.sh GAME_FOLDER [RUNNER]   (see README.md in this folder)
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
game="$(cd "$1" && pwd)"
runner="${2:-$root/tools/headless_zelda3}"
. "$here/classic_shots.sh"

out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
for ref in $refs; do
  set --
  for frame in $frames; do set -- "$@" --shot "$frame:$out/$ref-$frame.bmp"; done
  "$runner" --dir "$game" --config "$root/zelda3.ini" --ref "$ref" --script "$script" "$@" > "$out/$ref.txt"
done
failed=0
(cd "$out" && shasum -a 256 -c "$here/classic.sha256") > "$out/result.txt" 2>&1 || failed=1
grep -v ': OK$' "$out/result.txt" || true
echo "pictures: $(grep -c ': OK$' "$out/result.txt" || true) of $(wc -l < "$here/classic.sha256" | tr -d ' ') equal upstream's"

# After a difference the game tries the frame again without end: grep takes the first answer,
# and the closed pipe stops the game.
for ref in 0 2 8; do
  answer="$("$runner" --dir "$game" --config "$root/zelda3.ini" --ref "$ref" --script "$script" --verify 2>&1 |
    grep -m1 -E 'compare failed|ram compare:' || true)"
  case "$answer" in
    *'compare: active'*) echo "RAM, save $ref: equal to the ROM's" ;;
    *) echo "RAM, save $ref: FAILED (${answer:-no zelda3.sfc in the game folder?})"; failed=1 ;;
  esac
done
exit $failed
