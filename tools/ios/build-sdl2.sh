#!/bin/zsh
# Builds SDL2 as a static library for the iPad app and the Apple TV app (ios/Zelda3.xcodeproj):
# arm64, for the SDKs given (default: iphoneos and iphonesimulator; for the Apple TV:
# appletvos and appletvsimulator).
#
# Output: build/sdl2-ios/include/SDL2, build/sdl2-ios/<sdk>/libSDL2.a,
# build/sdl2-ios/bin/sdl2-config (compiler flags only).
# The SDL2 release and where it comes from: tools/sdl2-source.sh.
set -euo pipefail

# The oldest iOS and tvOS that the library runs on.
min_os=27.0

root="${0:A:h:h:h}"
source "$root/tools/sdl2-source.sh"
out="$root/build/sdl2-ios"
work="$deps/sdl2-ios"
export DEVELOPER_DIR="${DEVELOPER_DIR:-/Applications/Xcode-beta.app/Contents/Developer}"

sdks=($@)
(( $#sdks )) || sdks=(iphoneos iphonesimulator)
for sdk in $sdks; do
  lib="$out/$sdk/libSDL2.a"
  if [[ -f "$lib" && "$(cat "$out/$sdk/VERSION" 2>/dev/null)" == "$version $min_os" ]]; then
    echo "SDL2 $version for $sdk is already built in $out"
    continue
  fi
  # The Mac build unpacks the same source. xcodebuild writes nothing in it.
  [[ -d "$src" ]] || sdl2_source
  if [[ $sdk == appletv* ]]; then
    target="Static Library-tvOS" min="TVOS_DEPLOYMENT_TARGET=$min_os"
  else
    target="Static Library-iOS" min="IPHONEOS_DEPLOYMENT_TARGET=$min_os"
  fi
  mkdir -p "$out/$sdk" "$out/include/SDL2" "$out/bin"
  # SDL2 has its Metal shaders compiled in a header. The project also compiles their source,
  # which needs Xcode's separate Metal Toolchain and gives nothing to a static library: skip it.
  xcodebuild -project "$src/Xcode/SDL/SDL.xcodeproj" -target "$target" -configuration Release \
    -sdk $sdk ARCHS=arm64 ONLY_ACTIVE_ARCH=NO $min \
    EXCLUDED_SOURCE_FILE_NAMES=SDL_shaders_metal.metal \
    SYMROOT="$work" OBJROOT="$work/obj" build > "$deps/sdl2-ios-$sdk.log" 2>&1 || {
    tail -30 "$deps/sdl2-ios-$sdk.log" >&2
    exit 1
  }
  cp "$work/Release-$sdk/libSDL2.a" "$lib"
  # SDL_config.h picks SDL_config_iphoneos.h by itself, also for tvOS.
  cp "$src"/include/*.h "$out/include/SDL2/"
  # sdl2-config for the Makefile: it needs only the compiler flags.
  print -r -- '#!/bin/sh
[ "$1" = --cflags ] && echo "-I'"$out"'/include/SDL2 -D_THREAD_SAFE"' > "$out/bin/sdl2-config"
  chmod +x "$out/bin/sdl2-config"
  echo "$version $min_os" > "$out/$sdk/VERSION"
  echo "Built $lib (SDL2 $version, $sdk $min_os and later)"
done
