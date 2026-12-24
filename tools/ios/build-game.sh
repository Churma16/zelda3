#!/bin/zsh
# Builds the game as a static library for the iPad app and the Apple TV app
# (ios/Zelda3.xcodeproj): arm64, for the SDKs given (default: iphoneos and iphonesimulator;
# for the Apple TV: appletvos and appletvsimulator). The app's own main calls the game's
# main(), which has the name zelda3_main here.
# It builds from a fresh copy of the sources with the Makefile's flags, so the objects of
# a normal `make` stay as they are. An SDK whose library is newer than the sources is skipped.
#
# Output: build/ios/<sdk>/libzelda3.a
set -euo pipefail

# The oldest iOS and tvOS that the library runs on.
min_os=27.0

root="${0:A:h:h:h}"
export DEVELOPER_DIR="${DEVELOPER_DIR:-/Applications/Xcode-beta.app/Contents/Developer}"

sdks=($@)
(( $#sdks )) || sdks=(iphoneos iphonesimulator)
"$root/tools/ios/build-sdl2.sh" $sdks

for sdk in $sdks; do
  out="$root/build/ios/$sdk"
  lib="$out/libzelda3.a"
  inputs=("$root/src" "$root/snes" "$root/third_party" "$root/Makefile" "$0")
  if [[ -f "$lib" && -z "$(find $inputs -type f -newer "$lib" -not -name '*.o' -print -quit)" ]]; then
    echo "$lib is up to date"
    continue
  fi
  rm -rf "$out"
  mkdir -p "$out"
  rsync -a --exclude '*.o' "$root/src" "$root/snes" "$root/third_party" "$root/Makefile" "$out/"
  cd "$out"
  # Every source of the Makefile but the OpenGL renderer: iPadOS and tvOS have no desktop OpenGL.
  srcs=(src/*.c snes/*.c third_party/opus-1.3.1-stripped/opus_decoder_amalgam.c)
  srcs=(${srcs:#src/(opengl|glsl_shader).c})
  objs=(${srcs/%.c/.o})
  target="arm64-apple-ios$min_os"
  [[ $sdk == appletv* ]] && target="arm64-apple-tvos$min_os"
  [[ $sdk == *simulator ]] && target+="-simulator"
  PATH="$root/build/sdl2-ios/bin:$PATH" make -j"$(sysctl -n hw.ncpu)" $objs \
    CC="xcrun -sdk $sdk clang -target $target -DZELDA3_MAIN=zelda3_main" > build.log 2>&1 || {
    tail -30 build.log >&2
    exit 1
  }
  xcrun libtool -static -o libzelda3.a $objs
  echo "Built $lib ($sdk $min_os and later)"
done
