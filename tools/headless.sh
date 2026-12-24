#!/bin/sh
# Builds tools/headless_zelda3 from the objects that `make` built.
# Run `make` first. See tools/headless.c for the options.
set -e
cd "$(dirname "$0")/.."
OBJS=$(ls src/*.o snes/*.o | grep -v '^src/main.o$')
# A copy of src/main.c with main() renamed, so headless.c can call its static helpers.
sed -e 's/^int main(int argc, char\*\* argv) {/int zelda3_sdl_main(int argc, char** argv) {/' \
    -e 's/^#undef main$//' src/main.c > tools/main_copy.inc
grep -q zelda3_sdl_main tools/main_copy.inc
cc -O2 -Werror -I . -I src $(sdl2-config --cflags) -DSYSTEM_VOLUME_MIXER_AVAILABLE=0 \
  -c tools/headless.c -o tools/headless.o
cc tools/headless.o $OBJS third_party/gl_core/gl_core_3_1.o \
  third_party/opus-1.3.1-stripped/opus_decoder_amalgam.o \
  -o tools/headless_zelda3 $(sdl2-config --libs) -lm
echo "Built tools/headless_zelda3"
