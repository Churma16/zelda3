// Modern mode: the secret detector gem (G-2 in docs/modern-tracker.md).
// Earned with the Master Sword. Near a secret that the save has not found, the gem in the HUD
// pulses, faster as Link gets closer. Closer still, it also ticks and rumbles the gamepad.
// It reads RAM and the secret list. Its only write to game state is a sound effect, queued
// after the frame's game code when the port is free, so the game's own sounds go first.
#include "modern.h"
#include "secrets.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "messaging.h"
#include "snes/ppu.h"

enum {
  kGem_Range = 320,       // pixels: the gem pulses inside this distance
  kGem_SoundRange = 160,  // and ticks and rumbles inside this one
  kGem_SlowPeriod = 90,   // frames between pulses at the edge of the range
  kGem_FastPeriod = 12,   // and next to the secret
  kGem_FlashFrames = 16,
  kGem_Sfx = 0x20,        // the menu cursor tick
};

static int g_gem_timer, g_gem_flash, g_gem_strength;  // strength 0-256

bool SecretGem_Earned(void) {
  return (enhanced_features1 & kFeatures1_SecretDetector) && (savegame_has_master_sword_flags & 0x40);
}

// Play outdoors (module 11: the special areas, such as the Master Sword's grove) or indoors.
static bool Gem_InPlay(void) {
  return player_is_indoors ? main_module_index == 7 : main_module_index == 9 || main_module_index == 11;
}

// The text box with the message that Link got the gem (src/earned.c) is open.
static bool Gem_MessageShows(void) {
  return main_module_index == 14 && submodule_index == 2 && dialogue_message_index == kEarnedText_Base;
}

static int IntSqrt(int v) {
  int r = 0;
  while ((r + 1) * (r + 1) <= v)
    r++;
  return r;
}

static int Gem_Distance(int dx, int dy) {
  if (dx < -kGem_Range || dx > kGem_Range || dy < -kGem_Range || dy > kGem_Range)
    return kGem_Range;
  return IntSqrt(dx * dx + dy * dy);
}

// The distance from Link to the nearest secret not found, or kGem_Range when there is none
// in range. Outdoors: the secrets of the current world (or of the special area). Indoors: of
// the current room and of the rooms on the same floor of the dungeon.
static int Gem_Nearest(void) {
  int n = Secrets_Count(), best = kGem_Range;
  int lx = link_x_coord + 8, ly = link_y_coord + 12;
  if (!player_is_indoors) {
    int area = BYTE(overworld_screen_index);
    for (int i = 0; i < n; i++) {
      const Secret *s = Secrets_Get(i);
      if (s->indoors || (area < 0x80 ? s->where >= 0x80 || ((s->where ^ area) & 0x40) : s->where != area))
        continue;
      int d = Gem_Distance(s->x - lx, s->y - ly);
      if (d < best && !Secrets_IsFound(i))
        best = d;
    }
  } else {
    int room = dungeon_room_index;
    const uint8 *floor = GetDungmapFloorRooms();
    for (int i = 0; i < n; i++) {
      const Secret *s = Secrets_Get(i);
      if (!s->indoors)
        continue;
      bool near = s->where == room;
      for (int j = 0; j < 25 && !near && floor && room < 0x100; j++)
        near = floor[j] != 0x0f && floor[j] == s->where;
      if (!near)
        continue;
      int sx = (s->where & 0xf) * 512 + s->x, sy = (s->where >> 4 & 0xf) * 512 + s->y;
      int d = Gem_Distance(sx - lx, sy - ly);
      if (d < best && !Secrets_IsFound(i))
        best = d;
    }
  }
  return best;
}

void SecretGem_AfterFrame(void) {
  if (g_gem_flash)
    g_gem_flash--;
  // The gem pulses under its message.
  if (Gem_MessageShows() && SecretGem_Earned() && !(frame_counter & 31))
    g_gem_flash = kGem_FlashFrames;
  bool play = Gem_InPlay();
  if (!SecretGem_Earned() || !play || submodule_index != 0) {
    g_gem_strength = 0;
    return;
  }
  int d = Gem_Nearest();
  if (d >= kGem_Range) {
    g_gem_strength = 0, g_gem_timer = 0;
    return;
  }
  g_gem_strength = (kGem_Range - d) * 256 / kGem_Range;
  int period = kGem_SlowPeriod - (kGem_SlowPeriod - kGem_FastPeriod) * g_gem_strength / 256;
  if (g_gem_timer > period)
    g_gem_timer = period;
  if (--g_gem_timer > 0)
    return;
  g_gem_timer = period;
  g_gem_flash = kGem_FlashFrames;
  if (d < kGem_SoundRange) {
    if (!sound_effect_2)
      sound_effect_2 = kGem_Sfx;
    uint16 strength = 0x3000 + 0x9000 * (kGem_SoundRange - d) / kGem_SoundRange;
    Vibration_Pulse(strength, strength, 4);
  }
}

// The gem, 12x10 pixels: o outline, h facet, w highlight, m body.
enum { kGem_W = 12, kGem_H = 10 };
static const char *const kGemArt[kGem_H] = {
  "   oooooo   ",
  "  ohhhwwho  ",
  " ohhhhhwwho ",
  "ohhhhhhhhhho",
  "ommmmmmmmmmo",
  " ommmmmmmmo ",
  "  ommmmmmo  ",
  "   ommmmo   ",
  "    ommo    ",
  "     oo     ",
};

static uint32 Gem_Mix(uint32 a, uint32 b, int t) {  // t 0-256: a to b
  uint32 r = (((a >> 16) & 0xff) * (256 - t) + ((b >> 16) & 0xff) * t) >> 8;
  uint32 g = (((a >> 8) & 0xff) * (256 - t) + ((b >> 8) & 0xff) * t) >> 8;
  uint32 bl = ((a & 0xff) * (256 - t) + (b & 0xff) * t) >> 8;
  return r << 16 | g << 8 | bl;
}

static bool Gem_IsSet(int x, int y) {
  return x >= 0 && x < kGem_W && y >= 0 && y < kGem_H && kGemArt[y][x] != ' ';
}

// Drawn left of the magic meter, where the HUD has room on every layout.
void SecretGem_Draw(OverlayCtx *ctx) {
  if (!SecretGem_Earned() || !ModernHud_Visible())
    return;
  bool play = Gem_InPlay();
  if (!play && !Gem_MessageShows())
    return;
  Ppu *ppu = g_zenv.ppu;
  int x0 = (ppu->hudSplitCol ? 0 : ppu->extraLeftRight + ppu->frameShiftX) + 5, y0 = 20 - ModernHud_Slide();
  // Grey when nothing is near; green by the strength, and brighter for a moment at each pulse.
  int flash = g_gem_flash * 256 / kGem_FlashFrames;
  int lit = g_gem_strength * 3 / 4 + flash / 2;
  if (lit > 256)
    lit = 256;
  static const uint32 kDim[3] = { 0x6c7c88, 0xb0bcc8, 0x404c58 };  // h, w, m
  static const uint32 kLit[3] = { 0x70f8c8, 0xffffff, 0x18b078 };
  for (int y = -1; y <= kGem_H; y++) {
    for (int x = -1; x <= kGem_W; x++) {
      if (Gem_IsSet(x, y)) {
        char c = kGemArt[y][x];
        int k = c == 'h' ? 0 : c == 'w' ? 1 : 2;
        uint32 color = c == 'o' ? 0x000000 : Gem_Mix(kDim[k], kLit[k], lit);
        Overlay_FillRect(ctx, x0 + x, y0 + y, 1, 1, color, 256);
      } else if (flash && (Gem_IsSet(x - 1, y) || Gem_IsSet(x + 1, y) || Gem_IsSet(x, y - 1) || Gem_IsSet(x, y + 1))) {
        Overlay_FillRect(ctx, x0 + x, y0 + y, 1, 1, 0x90ffd8, flash * 3 / 4);  // the glow of a pulse
      }
    }
  }
}
