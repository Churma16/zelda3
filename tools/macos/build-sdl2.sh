#!/bin/zsh
# Builds SDL2 as a static library for Apple silicon and Intel, macOS 15 and later.
# The one-app build links it into the game, so the game needs no Homebrew SDL2.
#
# Output: build/sdl2/include/SDL2, build/sdl2/lib/libSDL2.a, build/sdl2/bin/sdl2-config
# The SDL2 release and where it comes from: tools/sdl2-source.sh.
set -euo pipefail

min_macos=15.0

root="${0:A:h:h:h}"
source "$root/tools/sdl2-source.sh"
out="$root/build/sdl2"

if [[ -f "$out/lib/libSDL2.a" && "$(cat "$out/VERSION" 2>/dev/null)" == "$version" ]]; then
  echo "SDL2 $version is already built in $out"
  exit 0
fi

sdl2_source

jobs=$(sysctl -n hw.ncpu)
# SDL2 keeps the names of its source files in the library. The map takes the folder of this
# Mac off them, so an app for other people has no path of its builder in it.
map="-ffile-prefix-map=$deps=build"
for arch in arm64 x86_64; do
  host=$([[ $arch == arm64 ]] && echo aarch64-apple-darwin || echo x86_64-apple-darwin)
  work="$deps/sdl2-$arch"
  rm -rf "$work" "$work-install"
  mkdir -p "$work"
  (
    cd "$work"
    "$src/configure" --host="$host" --prefix="$work-install" \
      --disable-shared --enable-static --disable-video-x11 --disable-video-vulkan \
      CC="clang -arch $arch -mmacosx-version-min=$min_macos $map" \
      CXX="clang++ -arch $arch -mmacosx-version-min=$min_macos $map" \
      OBJC="clang -arch $arch -mmacosx-version-min=$min_macos $map" > configure.log
    make -j"$jobs" > make.log
    make install > install.log
  )
done

# The headers are shared. The two configs differ only in HAVE_IMMINTRIN_H (x86 only),
# so the shared config defines it for x86_64. Stop if anything else differs.
arm_cfg="$deps/sdl2-arm64-install/include/SDL2/SDL_config.h"
x86_cfg="$deps/sdl2-x86_64-install/include/SDL2/SDL_config.h"
undef='/* #undef HAVE_IMMINTRIN_H */'
if [[ "$(grep -c -F "$undef" "$arm_cfg")" != 1 ]] ||
   ! diff -q <(grep -v -F "$undef" "$arm_cfg") <(grep -v -F '#define HAVE_IMMINTRIN_H 1' "$x86_cfg") > /dev/null; then
  echo "error: SDL_config.h differs between arm64 and x86_64 in more than HAVE_IMMINTRIN_H" >&2
  exit 1
fi

rm -rf "$out"
mkdir -p "$out/lib" "$out/bin"
cp -R "$deps/sdl2-arm64-install/include" "$out/include"
awk -v undef="$undef" '$0 == undef { print "#ifdef __x86_64__"; print "#define HAVE_IMMINTRIN_H 1"; print "#endif"; next } { print }' \
  "$arm_cfg" > "$out/include/SDL2/SDL_config.h"
lipo -create "$deps/sdl2-arm64-install/lib/libSDL2.a" "$deps/sdl2-x86_64-install/lib/libSDL2.a" -output "$out/lib/libSDL2.a"
# sdl2-config for the Makefile: the shared prefix, without -arch flags.
sed -e "s|^prefix=.*|prefix=$out|" "$deps/sdl2-arm64-install/bin/sdl2-config" > "$out/bin/sdl2-config"
chmod +x "$out/bin/sdl2-config"
echo "$version" > "$out/VERSION"
echo "Built $out/lib/libSDL2.a ($(lipo -archs "$out/lib/libSDL2.a"))"
