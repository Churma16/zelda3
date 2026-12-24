#!/bin/zsh
# Builds the game for the one-app build as a static library, for Apple silicon and
# Intel, macOS 15 and later. launcher/build-app.sh links it into the launcher, with the
# static SDL2 (build-sdl2.sh). The game's main() has the name zelda3_main in it.
# It builds in build/universal from a fresh copy of the sources, so the objects of a
# normal `make` stay as they are.
#
# Output: build/universal/libzelda3.a
set -euo pipefail

root="${0:A:h:h:h}"
min_macos=15.0
out="$root/build/universal"

"$root/tools/macos/build-sdl2.sh"

rm -rf "$out"
mkdir -p "$out"
rsync -a --exclude '*.o' "$root/src" "$root/snes" "$root/third_party" "$root/Makefile" "$out/"
cd "$out"
srcs=(src/*.c snes/*.c third_party/gl_core/gl_core_3_1.c third_party/opus-1.3.1-stripped/opus_decoder_amalgam.c)
objs=(${srcs/%.c/.o})
PATH="$root/build/sdl2/bin:$PATH" make -j"$(sysctl -n hw.ncpu)" $objs \
  CC="cc -arch arm64 -arch x86_64 -mmacosx-version-min=$min_macos -DZELDA3_MAIN=zelda3_main" > build.log 2>&1 || {
  tail -30 build.log >&2
  exit 1
}
xcrun libtool -static -o libzelda3.a $objs
echo "Built $out/libzelda3.a ($(lipo -archs libzelda3.a), macOS $min_macos and later)"
