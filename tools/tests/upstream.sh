#!/bin/sh
# Makes classic.sha256 again: builds the upstream game as it is in this repo's history, plays
# the script of the classic check on it, and writes the checksums of its pictures.
# You need this only when the script changes, or after a merge of a newer upstream.
#
# usage: tools/tests/upstream.sh GAME_FOLDER [UPSTREAM_COMMIT]
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
game="$(cd "$1" && pwd)"
commit="${2:-45a149d}"  # the commit of snesrev/zelda3 that this fork starts from
. "$here/classic_shots.sh"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
git -C "$root" archive "$commit" | tar -x -C "$work"
cd "$work"
make -j4 zelda3 > build.log 2>&1 || { tail -20 build.log; exit 1; }
sed -e 's/^int main(int argc, char\*\* argv) {/int zelda3_sdl_main(int argc, char** argv) {/' \
    -e 's/^#undef main$//' src/main.c > main_copy.inc
cp "$here/upstream_runner.c" .
cc -O2 -I . -I src $(sdl2-config --cflags) -DSYSTEM_VOLUME_MIXER_AVAILABLE=0 upstream_runner.c \
  $(ls src/*.o snes/*.o | grep -v '^src/main.o$') third_party/gl_core/gl_core_3_1.o \
  third_party/opus-1.3.1-stripped/opus_decoder_amalgam.o -o upstream_runner $(sdl2-config --libs) -lm
mkdir shots
for ref in $refs; do
  set --
  for frame in $frames; do set -- "$@" "$frame:$work/shots/$ref-$frame.bmp"; done
  ./upstream_runner "$game" "$work/zelda3.ini" "$ref" "$script" "$@" > "$ref.log"
done
(cd shots && shasum -a 256 *.bmp) > classic.sha256
cp classic.sha256 "$here/classic.sha256"
echo "Wrote $here/classic.sha256: $(wc -l < classic.sha256 | tr -d ' ') pictures of upstream $commit"
