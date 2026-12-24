# The SDL2 release that the Apple builds use. Source this from zsh, with `root` set to
# the repo folder (tools/macos/build-sdl2.sh, tools/ios/build-sdl2.sh).
#
# The source comes from the official libsdl-org/SDL release. Set SDL2_TARBALL to use a
# copy you already have; its SHA-256 is checked either way.
version=2.32.10
sha256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
deps="$root/build/deps"
src="$deps/SDL2-$version"

# Unpacks a fresh copy of the release in $src.
sdl2_source() {
  local tarball="${SDL2_TARBALL:-$deps/SDL2-$version.tar.gz}"
  mkdir -p "$deps"
  if [[ ! -f "$tarball" ]]; then
    echo "Downloading SDL2 $version"
    curl -fsSL -o "$tarball" "https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL2-$version.tar.gz"
  fi
  if [[ "$(shasum -a 256 "$tarball" | cut -d' ' -f1)" != "$sha256" ]]; then
    echo "error: $tarball does not have the expected SHA-256" >&2
    exit 1
  fi
  rm -rf "$src"
  tar xzf "$tarball" -C "$deps"
}
