// The title screen on a wide screen (key WideTitleScreen): the picture goes on to both edges
// of the screen, in place of black sides. The art for the sides is ours, in the picture's own
// colors: tools/title_sides.py draws it and writes title_sides.h. Where the picture repeats
// itself the art only names the place, so the header holds no pixel of the game. The PPU
// draws it as part of BG2 (sideArt in snes/ppu.h), so it fades and flashes with the picture.
#include "zelda_rtl.h"
#include "variables.h"
#include "config.h"
#include "features.h"
#include "snes/ppu.h"
#include "title_sides.h"

void TitleSides_ConfigurePpu(void) {
  // The picture is on BG2 while the intro fades it in and waits (Intro_FadeInBg,
  // Intro_WaitPlayer).
  bool on = g_config.wide_title && main_module_index == 0 && (submodule_index == 7 || submodule_index == 8);
  g_zenv.ppu->sideArt = on ? kTitleSides : NULL;
  g_zenv.ppu->sideArtRows = kTitleSides_Rows;
}
