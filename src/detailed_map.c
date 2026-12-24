// Modern mode: the detailed world map (M-0 in docs/modern-tracker.md, key DetailedMap).
// X in the overworld opens it in place of the mode 7 map. Both worlds are drawn from the real
// area tiles, as the game's own loaders load them now (opened gates, bombed walls), and the
// map draws at 4 times the SNES resolution. The game holds still while it is open (A5).
// detailmap_state in RAM says the map is open; the view (scroll and zoom) is C memory.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modern.h"
#include "detailed_map.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "assets.h"
#include "overworld.h"
#include "load_gfx.h"
#include "hud.h"
#include "messaging.h"
#include "seamless.h"
#include "secrets.h"
#include "modern_slot.h"
#include "snes/ppu.h"

enum {
  kDmap_World = 4096,      // pixels per side of a world
  kDmap_Mips = 4,          // 2048, 1024, 512, 256 pixels per side
  kDmap_ChrWords = 0x2000, // the BG tiles: VRAM words 0x2000-0x3fff
  kDmap_ZoomSteps = 4,
  kDmap_IconScale = 3,
  kDmap_FogCell = 64,      // world pixels per side of a fog cell
  kDmap_TrailStep = 24,    // world pixels between trail points
  kDmap_TrailGap = 96,     // trail points further apart than this are not joined
  kDmap_Buzz = 0x3c,       // the error buzz of the file select screen
  kDmap_MaxRows = 32,      // rows of the map list
  kDmap_KeyRows = 5,       // the keyboard of pin notes: 5 rows of 13 units
  kDmap_KeyUnits = 13,
};

typedef struct DmapWorld {
  bool built[64];
  uint32 sig[64];
  uint8 *index;             // a BG color (palette * 16 + color) per world pixel; 0 is the backdrop
  uint32 pal[64][128];      // the BG colors of each area slot, as RGB
  uint32 *mip[kDmap_Mips];  // box-filtered RGB pictures, from 2048 pixels per side down
} DmapWorld;

static DmapWorld g_dmap[2];
static uint8 g_dmap_ram[0x20000];
static uint16 g_dmap_vram[0x8000];
static uint16 g_dmap_map16[64 * 64];
static uint16 g_dmap_chr[kDmap_ChrWords];
static uint16 g_dmap_cgram[128];
// The cloud layer (BG1) that shows through the see-through pixels of Death Mountain and the
// Pyramid: its map16 cells (32 x 32, a 512 pixel square that repeats), the shift from world
// pixels to layer pixels, and the backdrop color with the fixed color added.
static uint16 g_dmap_overlay[64 * 32];
static bool g_dmap_has_overlay;
static int g_dmap_overlay_dx, g_dmap_overlay_dy;
static uint16 g_dmap_backdrop;
// The map's own sprite tiles (characters 0x60-0x7f) and the sprite colors, for the goals.
static uint8 g_dmap_icon_chr[32 * 32];
static uint32 g_dmap_icon_pal[128];

static int g_dmap_world;  // 0 Light World, 1 Dark World
static float g_dmap_cx, g_dmap_cy, g_dmap_zoom;  // the wanted view center, and the zoom now
static float g_dmap_vx, g_dmap_vy;              // the drawn view center: the map fills the view
static int g_dmap_step, g_dmap_hold;
static uint32 g_dmap_clock;
static int g_dmap_map_w, g_dmap_map_h;  // the map space of the last frame, in output pixels
// The map list (M-4, M-6): Start opens it over the map.
static bool g_dmap_list;
static int g_dmap_list_row = 1, g_dmap_list_top;
// The note of a pin (M-5), written with an on-screen keyboard.
static int g_dmap_note = -1;  // the pin, or -1
static int g_dmap_key_row, g_dmap_key_col;
static bool g_dmap_lower;
static int g_dmap_repeat;  // frames a direction has been held, for key repeat

bool DetailedMap_IsOpen(void) {
  if (ModernFiles_IsOpen())
    return true;
  if (detailmap_state == kDetailedMap_Menu)
    return (enhanced_features1 & kFeatures1_ModernMenu) != 0;
  return detailmap_state != 0 && (enhanced_features1 & kFeatures1_DetailedMap);
}

static int g_dmap_zoom_key;  // a zoom key for the next frame of the open map

void DetailedMap_ZoomKey(int dir) {
  if (detailmap_state)
    g_dmap_zoom_key = dir;
}

static uint32 Dmap_Rgb(uint16 c) {
  uint32 r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
  return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

// ---- What the player has seen: fog cells and the trail, kept per save slot (A7)

static bool Dmap_Visited(const ModernSlotData *d, int world, int cx, int cy) {
  if ((unsigned)cx >= kModernSlot_FogCells || (unsigned)cy >= kModernSlot_FogCells)
    return true;
  int i = cy * kModernSlot_FogCells + cx;
  return d->visited[world][i >> 3] >> (i & 7) & 1;
}

// Once per frame of play: the fog cells on screen are seen, and Link's way adds to the trail.
void DetailedMap_Record(void) {
  if (main_module_index != 9 || submodule_index != 0 || overworld_screen_index >= 0x80)
    return;
  ModernSlotData *d = ModernSlot_Data();
  int world = overworld_screen_index >> 6 & 1;
  int side = Zoom_Active() ? g_zoom.side : g_zenv.ppu->extraLeftRight;
  int top = Zoom_Active() ? g_zoom.top : 0, bottom = Zoom_Active() ? g_zoom.bottom : 0;
  int x0 = IntMax(BG2HOFS_copy2 - side, 0), x1 = IntMin(BG2HOFS_copy2 + 256 + side, kDmap_World) - 1;
  int y0 = IntMax(BG2VOFS_copy2 - top, 0), y1 = IntMin(BG2VOFS_copy2 + 224 + bottom, kDmap_World) - 1;
  for (int cy = y0 / kDmap_FogCell; cy <= y1 / kDmap_FogCell; cy++) {
    for (int cx = x0 / kDmap_FogCell; cx <= x1 / kDmap_FogCell; cx++) {
      int i = cy * kModernSlot_FogCells + cx;
      d->visited[world][i >> 3] |= 1 << (i & 7);
    }
  }
  int lx = link_x_coord + 8, ly = link_y_coord + 12;
  int last = (d->trail_head + kModernSlot_TrailPoints - 1) % kModernSlot_TrailPoints;
  if (d->trail_count == 0 || d->trail_world[last] != world ||
      abs(d->trail_x[last] - lx) + abs(d->trail_y[last] - ly) >= kDmap_TrailStep) {
    d->trail_x[d->trail_head] = lx, d->trail_y[d->trail_head] = ly, d->trail_world[d->trail_head] = world;
    d->trail_head = (d->trail_head + 1) % kModernSlot_TrailPoints;
    if (d->trail_count < kModernSlot_TrailPoints)
      d->trail_count++;
  }
}

// ---- Building the pictures

// The area that loads slot |slot| (0-63): the slot itself, or the top left of a big area.
static int Dmap_Parent(int slot) {
  static int8 parent[64] = { -1 };
  if (parent[0] < 0) {
    memset(parent, -1, sizeof(parent));
    for (int s = 0; s < 64; s++) {
      if (parent[s] >= 0)
        continue;
      parent[s] = s;
      if (!kOverworldMapIsSmall[s])
        parent[s + 1] = parent[s + 8] = parent[s + 9] = s;
    }
  }
  return parent[slot];
}

// Changes when the area would load differently: its events and the story progress.
static uint32 Dmap_Signature(int area) {
  uint32 s = sram_progress_indicator;
  int n = kOverworldMapIsSmall[area & 63] ? 1 : 4;
  for (int i = 0; i < n; i++)
    s = s * 31 + save_ow_event_info[area + (i & 1) + (i >> 1) * 8];
  return s | 0x80000000;
}

// The overlay that Overworld_LoadOverlays2 loads and shows (TS_copy) behind an area, or 0. The
// forest fog and the rain are left out: the map shows the land under them.
static int Dmap_OverlayScreen(int area) {
  switch (area) {
  case 0x03: case 0x05: case 0x07: return 0x95;  // Death Mountain clouds
  case 0x43: case 0x45: case 0x47: return 0x9c;
  case 0x5b: return 0x96;                         // the Pyramid's sky
  default: return 0;
  }
}

// Runs the game's area loaders on a copy of RAM and VRAM: the area's map16 cells, BG tiles
// and BG colors.
static void Dmap_LoadArea(int area) {
  memcpy(g_dmap_ram, g_ram, sizeof(g_dmap_ram));
  memcpy(g_dmap_vram, g_zenv.vram, sizeof(g_dmap_vram));
  Seamless_SetSandbox(true);
  BYTE(overworld_screen_index) = area;
  BYTE(overworld_area_index) = area;
  Overworld_LoadGFXAndScreenSize();
  Overworld_DecompressAndDrawAllQuadrants();
  Overworld_HandleOverlaysAndBombDoors();
  memcpy(g_dmap_map16, dung_bg2, sizeof(g_dmap_map16));
  InitializeTilesets();
  memcpy(g_dmap_chr, &g_zenv.vram[0x2000], sizeof(g_dmap_chr));
  // The animated tiles (water, clouds): the NMI copies their first frame to VRAM 0x3c00.
  int a = area & 0xbf;
  DecompressAnimatedOverworldTiles(a == 3 || a == 5 || a == 7 ? 0x58 : 0x5a);
  memcpy(&g_dmap_chr[0x3c00 - 0x2000], &g_ram[0xa680], 0x400);
  OverworldLoadScreensPaletteSet();  // the main colors: Death Mountain has its own
  Overworld_LoadPalettes(kOverworldBgPalettes[area], overworld_sprite_palettes[area]);
  Overworld_CopyPalettesToCache();
  int overlay = Dmap_OverlayScreen(area);
  g_dmap_has_overlay = overlay != 0;
  if (overlay) {
    // The game's camera at the top left of the area (the Pyramid's sky scrolls slower).
    BG2HOFS_copy2 = (area & 7) * 512 + 0x170, BG2VOFS_copy2 = (area >> 3 & 7) * 512;
    submodule_index = 0;
    Overworld_SetFixedColAndScroll();
    g_dmap_overlay_dx = BG1HOFS_copy2 - BG2HOFS_copy2, g_dmap_overlay_dy = BG1VOFS_copy2 - BG2VOFS_copy2;
    uint16 fixed = (COLDATA_copy0 & 31) | (COLDATA_copy1 & 31) << 5 | (COLDATA_copy2 & 31) << 10;
    uint16 b = main_palette_buffer[0], sum = 0;
    for (int sh = 0; sh < 15; sh += 5)  // color math: add, each part stops at 31
      sum |= IntMin((b >> sh & 31) + (fixed >> sh & 31), 31) << sh;
    g_dmap_backdrop = sum;
    Overworld_DecompressAndDrawOneQuadrant(dung_bg1, overlay);
    memcpy(g_dmap_overlay, dung_bg1, sizeof(g_dmap_overlay));
  } else if (sram_progress_indicator >= 2) {
    Overworld_SetFixedColAndScroll();
  }
  memcpy(g_dmap_cgram, main_palette_buffer, sizeof(g_dmap_cgram));
  if (overlay)
    g_dmap_cgram[0] = g_dmap_backdrop;
  Seamless_SetSandbox(false);
  memcpy(g_zenv.vram, g_dmap_vram, sizeof(g_dmap_vram));
  memcpy(g_ram, g_dmap_ram, sizeof(g_dmap_ram));
}

// The colors (palette * 16 + color, 0 where see-through) of one map16 cell into |dst|.
static void Dmap_DrawMap16(uint8 *dst, int stride, int m) {
  if (m >= kMap16ToMap8_SIZE / 8)
    m = 0;
  for (int q = 0; q < 4; q++) {
    uint16 e = kMap16ToMap8[m * 4 + q];
    const uint16 *t = &g_dmap_chr[((e & 0x3ff) * 16) & (kDmap_ChrWords - 1)];
    int pal = (e >> 10 & 7) * 16;
    uint8 *d = dst + (q >> 1) * 8 * stride + (q & 1) * 8;
    for (int r = 0; r < 8; r++, d += stride) {
      int rr = (e & 0x8000) ? 7 - r : r;
      uint32 lo = t[rr], hi = t[rr + 8];
      for (int c = 0; c < 8; c++) {
        int b = (e & 0x4000) ? c : 7 - c;
        int col = (lo >> b & 1) | (lo >> (b + 8) & 1) << 1 | (hi >> b & 1) << 2 | (hi >> (b + 8) & 1) << 3;
        d[c] = col ? pal + col : 0;
      }
    }
  }
}

static void Dmap_DrawArea(DmapWorld *w, int area) {
  int slot = area & 63, size = kOverworldMapIsSmall[slot] ? 32 : 64;
  int x0 = (slot & 7) * 512, y0 = (slot >> 3) * 512;
  for (int cy = 0; cy < size; cy++) {
    for (int cx = 0; cx < size; cx++)
      Dmap_DrawMap16(&w->index[(y0 + cy * 16) * kDmap_World + x0 + cx * 16], kDmap_World,
                     g_dmap_map16[cy * 64 + cx]);
  }
  if (g_dmap_has_overlay) {
    // The cloud layer fills the see-through pixels, as the color math shows it in the game.
    static uint8 layer[512 * 512];
    for (int cy = 0; cy < 32; cy++) {
      for (int cx = 0; cx < 32; cx++)
        Dmap_DrawMap16(&layer[cy * 16 * 512 + cx * 16], 512, g_dmap_overlay[cy * 64 + cx]);
    }
    for (int y = y0; y < y0 + size * 16; y++) {
      uint8 *dst = &w->index[y * kDmap_World];
      const uint8 *src = &layer[((y + g_dmap_overlay_dy) & 511) * 512];
      for (int x = x0; x < x0 + size * 16; x++) {
        if (dst[x] == 0)
          dst[x] = src[(x + g_dmap_overlay_dx) & 511];
      }
    }
  }
  for (int i = 0; i < (size == 64 ? 4 : 1); i++) {
    uint32 *pal = w->pal[slot + (i & 1) + (i >> 1) * 8];
    for (int j = 0; j < 128; j++)
      pal[j] = Dmap_Rgb(g_dmap_cgram[j]);
  }
}

static void Dmap_BuildMips(DmapWorld *w) {
  int n = kDmap_World / 2;
  uint32 *m = w->mip[0];
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      const uint32 *pal = w->pal[(y >> 8) * 8 + (x >> 8)];
      const uint8 *s = &w->index[(y * 2) * kDmap_World + x * 2];
      uint32 a = pal[s[0]], b = pal[s[1]], c = pal[s[kDmap_World]], d = pal[s[kDmap_World + 1]];
      uint32 rb = ((a & 0xff00ff) + (b & 0xff00ff) + (c & 0xff00ff) + (d & 0xff00ff) + 0x20002) >> 2 & 0xff00ff;
      uint32 g = ((a & 0xff00) + (b & 0xff00) + (c & 0xff00) + (d & 0xff00) + 0x200) >> 2 & 0xff00;
      m[y * n + x] = rb | g;
    }
  }
  for (int l = 1; l < kDmap_Mips; l++, n >>= 1) {
    const uint32 *src = w->mip[l - 1];
    uint32 *dst = w->mip[l];
    int h = n / 2;
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < h; x++) {
        const uint32 *s = &src[(y * 2) * n + x * 2];
        uint32 a = s[0], b = s[1], c = s[n], d = s[n + 1];
        uint32 rb = ((a & 0xff00ff) + (b & 0xff00ff) + (c & 0xff00ff) + (d & 0xff00ff) + 0x20002) >> 2 & 0xff00ff;
        uint32 g = ((a & 0xff00) + (b & 0xff00) + (c & 0xff00) + (d & 0xff00) + 0x200) >> 2 & 0xff00;
        dst[y * h + x] = rb | g;
      }
    }
  }
}

// Draws the areas that changed since the last build. The first build of a world loads all of
// its areas.
static void Dmap_BuildWorld(int world) {
  DmapWorld *w = &g_dmap[world];
  if (!w->index) {
    w->index = calloc(kDmap_World * kDmap_World, 1);
    for (int l = 0; l < kDmap_Mips; l++)
      w->mip[l] = malloc(sizeof(uint32) * (kDmap_World >> (l + 1)) * (kDmap_World >> (l + 1)));
  }
  bool changed = false;
  for (int s = 0; s < 64; s++) {
    if (Dmap_Parent(s) != s)
      continue;
    int area = s | world << 6;
    uint32 sig = Dmap_Signature(area);
    if (w->built[s] && w->sig[s] == sig)
      continue;
    Dmap_LoadArea(area);
    Dmap_DrawArea(w, area);
    w->built[s] = true, w->sig[s] = sig;
    changed = true;
  }
  if (changed)
    Dmap_BuildMips(w);
}

// The sprite tiles and colors of the mode 7 map, for the pendants, crystals and the X.
static void Dmap_LoadIcons(void) {
  memcpy(g_dmap_ram, g_ram, sizeof(g_dmap_ram));
  load_chr_halfslot_even_odd = 0x10;
  Graphics_LoadChrHalfSlot();
  memcpy(g_dmap_icon_chr, &g_ram[0x11000], sizeof(g_dmap_icon_chr));
  LoadActualGearPalettes();
  for (int i = 0; i < 128; i++)
    g_dmap_icon_pal[i] = Dmap_Rgb(main_palette_buffer[128 + i]);
  memcpy(g_ram, g_dmap_ram, sizeof(g_dmap_ram));
}

// ---- The view

static float Dmap_FitZoom(void) {
  int w = g_dmap_map_w ? g_dmap_map_w : 1000, h = g_dmap_map_h ? g_dmap_map_h : 800;
  return (float)(w < h ? w : h) / kDmap_World;
}

static float Dmap_StepZoom(int step) {
  static const float kZooms[kDmap_ZoomSteps] = { 0, 0.5f, 1.0f, 2.0f };
  float fit = Dmap_FitZoom();
  return step == 0 || kZooms[step] < fit ? fit : kZooms[step];
}

// A view center on one axis that keeps a view of |half| world pixels each way on the world.
static float Dmap_ClampAxis(float c, float half) {
  return half * 2 >= kDmap_World ? kDmap_World / 2 : c < half ? half : c > kDmap_World - half ? kDmap_World - half : c;
}

static void Dmap_ClampView(float zoom, float *cx, float *cy) {
  *cx = Dmap_ClampAxis(*cx, g_dmap_map_w / zoom * 0.5f);
  *cy = Dmap_ClampAxis(*cy, g_dmap_map_h / zoom * 0.5f);
}

// The cross: the place that A pins or flies to. It is the wanted center, held on the world.
// It is the view's middle, except where the view stops at the world's edge: there the cross
// goes on toward the edge.
static void Dmap_Cross(float *x, float *y) {
  *x = g_dmap_cx < 0 ? 0 : g_dmap_cx > kDmap_World - 1 ? kDmap_World - 1 : g_dmap_cx;
  *y = g_dmap_cy < 0 ? 0 : g_dmap_cy > kDmap_World - 1 ? kDmap_World - 1 : g_dmap_cy;
}

static bool Dmap_LinkIsHere(void) {
  return BYTE(overworld_screen_index) < 0x80 && (BYTE(overworld_screen_index) >> 6) == g_dmap_world;
}

static bool Dmap_CanSwitchWorld(void) {
  return sram_progress_indicator >= 3 || (overworld_screen_index & 0x40);
}

bool DetailedMap_GroupShown(int group) {
  return !(ModernSlot_Data()->map_hide & (1 << group));
}

bool DetailedMap_MarkShown(int group, bool found) {
  if (!DetailedMap_GroupShown(group))
    return false;
  if (!(enhanced_features1 & kFeatures1_MapAllSecrets))
    return found;
  int show = ModernSlot_Data()->map_show;
  return show == kMapShow_Left ? !found : show == kMapShow_Found ? found : true;
}

// The view of the world map as it opens: the world that Link is in, with him in the middle, at
// the zoom that the player chose last.
static void Dmap_StartView(void) {
  g_dmap_list = false, g_dmap_note = -1, g_dmap_repeat = 0;
  g_dmap_world = (overworld_screen_index & 0x40) ? 1 : 0;
  Dmap_BuildWorld(g_dmap_world);
  Dmap_LoadIcons();
  g_dmap_step = IntMin(ModernSlot_MapZoom(kMapZoom_World), kDmap_ZoomSteps - 1);
  g_dmap_zoom = Dmap_StepZoom(g_dmap_step);
  g_dmap_cx = link_x_coord + 8, g_dmap_cy = link_y_coord + 12;
  g_dmap_hold = 0;
}

void DetailedMap_Open(void) {
  detailmap_state = kDetailedMap_World;
  Dmap_StartView();
  sound_effect_2 = kDmap_Sfx;
}

// A snapshot can hold an open map: the game saves one when it quits. The map's picture and
// view are not in the snapshot, so the next frame of the map makes them again
// (DetailedMap_HoldsGame). Without this a map loaded by a new run of the game is an empty
// frame.
static bool g_dmap_loaded;

void DetailedMap_OnStateLoaded(void) {
  g_dmap_loaded = true;
}

static void Dmap_Close(void) {
  detailmap_state = 0;
  sound_effect_2 = kDmap_Sfx;
}

// A at the cross: opens the note of the pin there, or puts a pin down and opens its note.
static void Dmap_PinAction(void) {
  ModernSlotData *d = ModernSlot_Data();
  float reach = 20 / g_dmap_zoom, cx, cy;
  Dmap_Cross(&cx, &cy);
  int free_slot = -1;
  d->map_hide &= ~kMapHide_Pins;
  for (int i = 0; i < kModernSlot_Pins; i++) {
    ModernPin *p = &d->pins[i];
    if (!p->used) {
      if (free_slot < 0)
        free_slot = i;
    } else if (p->world == g_dmap_world && fabsf(p->x - cx) <= reach && fabsf(p->y - cy) <= reach) {
      g_dmap_note = i;
      sound_effect_2 = kDmap_Tick;
      return;
    }
  }
  if (free_slot < 0) {
    sound_effect_1 = kDmap_Buzz;  // all pins are in use
    return;
  }
  ModernPin *p = &d->pins[free_slot];
  p->x = (uint16)cx, p->y = (uint16)cy, p->world = g_dmap_world, p->used = 1;
  memset(d->notes[free_slot], 0, kModernSlot_NoteChars);
  g_dmap_note = free_slot;
  sound_effect_2 = kDmap_Tick;
}

// Fast travel: the bird's drop points show on the map of Link's world when the flute would
// call the bird now (in the Dark World: with the key DarkWorldBird, and also before a point
// is open).
static bool Dmap_ShowsBirdPoints(void) {
  return FastTravel_ShowsPoints(g_dmap_world);
}

// Returns the open point under the view's middle (the cross), or -1.
// The bird's point under the cross, or -1. A closed point counts only with |closed|.
static int Dmap_BirdPointUnderCross(bool closed) {
  if (!Dmap_ShowsBirdPoints() || g_dmap_step == 0 || (!closed && !FastTravel_CanCall()))
    return -1;
  float reach = 24 / g_dmap_zoom, cx, cy;
  Dmap_Cross(&cx, &cy);
  for (int k = 0; k < kFastTravel_Points; k++) {
    int x, y;
    const char *name;
    FastTravel_Point(g_dmap_world, k, &x, &y, &name);
    if ((closed || FastTravel_PointOpen(g_dmap_world, k)) && fabsf(x - cx) <= reach && fabsf(y - cy) <= reach)
      return k;
  }
  return -1;
}

// The point that the bird can fly to from the cross.
static int Dmap_BirdPointAtCross(void) {
  return Dmap_BirdPointUnderCross(false);
}

// Directions pressed this frame, and again every 4 frames once held for 16.
static uint8 Dmap_RepeatDirs(void) {
  uint8 held = joypad1H_last & kJoypadH_AnyDir;
  g_dmap_repeat = held ? g_dmap_repeat + 1 : 0;
  uint8 dirs = filtered_joypad_H & kJoypadH_AnyDir;
  if (g_dmap_repeat > 16 && (g_dmap_repeat & 3) == 0)
    dirs |= held;
  return dirs;
}

static void Dmap_GoTo(int world, float x, float y, int step) {
  if (world != g_dmap_world) {
    g_dmap_world = world;
    Dmap_BuildWorld(world);
  }
  g_dmap_cx = x, g_dmap_cy = y, g_dmap_step = step;
}

// ---- The map list (M-4: a checklist of places, M-6: what the maps show)

enum { kRow_Header, kRow_Group, kRow_Show, kRow_Layer, kRow_World, kRow_Dungeon };
typedef struct DmapRow {
  uint8 kind, arg;
} DmapRow;

static const char *const kDmap_GroupNames[kSecretGroups] = { "Heart pieces", "Chests", "Hidden places", "Keys under pots" };
static const char *const kDmap_LayerNames[3] = { "Fog", "Trail", "Pins" };
static const uint8 kDmap_LayerBits[3] = { kMapHide_Fog, kMapHide_Trail, kMapHide_Pins };
static const char *const kDmap_ShowNames[kMapShow_Count] = { "All", "Only left", "Only found" };
const char *const kDmap_DungeonNames[kSecrets_Dungeons] = {
  "Sewers", "Hyrule Castle", "Eastern Palace", "Desert Palace", "Castle Tower", "Swamp Palace",
  "Palace of Darkness", "Misery Mire", "Skull Woods", "Ice Palace", "Tower of Hera", "Thieves' Town",
  "Turtle Rock", "Ganon's Tower" };
static const uint8 kDmap_DungeonOrder[] = { 1, 2, 3, 10, 4, 6, 5, 8, 11, 9, 7, 12, 13 };  // as the story goes

// The rows of the list. The Dark World and its dungeons show once the map can show that world.
static int Dmap_ListRows(DmapRow *rows) {
  int n = 0;
  bool dark = Dmap_CanSwitchWorld();
  rows[n++] = (DmapRow){ kRow_Header, 0 };
  for (int g = 0; g < kSecretGroups; g++)
    rows[n++] = (DmapRow){ kRow_Group, g };
  if (enhanced_features1 & kFeatures1_MapAllSecrets)
    rows[n++] = (DmapRow){ kRow_Show, 0 };
  for (int l = 0; l < 3; l++)
    rows[n++] = (DmapRow){ kRow_Layer, l };
  rows[n++] = (DmapRow){ kRow_Header, 1 };
  rows[n++] = (DmapRow){ kRow_World, 0 };
  if (dark)
    rows[n++] = (DmapRow){ kRow_World, 1 };
  for (int i = 0; i < (int)countof(kDmap_DungeonOrder); i++) {
    uint16 x, y;
    uint8 world;
    int d = kDmap_DungeonOrder[i];
    if (Secrets_DungeonDoor(d, &x, &y, &world) && (world == 0 || dark))
      rows[n++] = (DmapRow){ kRow_Dungeon, d };
  }
  return n;
}

// The secrets found and in all of a group row, or of a place row in the groups shown. A world
// has the secrets outdoors and in its caves and houses; a dungeon has its rooms.
static void Dmap_RowCount(DmapRow row, int *found, int *total) {
  *found = *total = 0;
  int n = Secrets_Count();
  for (int i = 0; i < n; i++) {
    const Secret *sc = Secrets_Get(i);
    bool in = row.kind == kRow_Group ? sc->group == row.arg
            : !DetailedMap_GroupShown(sc->group) ? false
            : row.kind == kRow_World ? sc->dungeon == kSecrets_NoDungeon && sc->map_world == row.arg
            : row.kind == kRow_Dungeon ? sc->dungeon == row.arg : false;
    if (in)
      (*total)++, *found += Secrets_IsFound(i);
  }
}

static void Dmap_ListActivate(DmapRow row, int dir) {
  ModernSlotData *d = ModernSlot_Data();
  uint16 x, y;
  uint8 world;
  switch (row.kind) {
  case kRow_Group:
    d->map_hide ^= 1 << row.arg;
    break;
  case kRow_Layer:
    d->map_hide ^= kDmap_LayerBits[row.arg];
    break;
  case kRow_Show:
    d->map_show = (d->map_show + (dir < 0 ? kMapShow_Count - 1 : 1)) % kMapShow_Count;
    break;
  case kRow_World:
    Dmap_GoTo(row.arg, kDmap_World / 2, kDmap_World / 2, 0);
    g_dmap_list = false;
    break;
  case kRow_Dungeon:
    if (Secrets_DungeonDoor(row.arg, &x, &y, &world))
      Dmap_GoTo(world, x, y, 2);
    g_dmap_list = false;
    break;
  }
  sound_effect_2 = kDmap_Tick;
}

static void Dmap_ListInput(void) {
  DmapRow rows[kDmap_MaxRows];
  int n = Dmap_ListRows(rows);
  if (filtered_joypad_H & (kJoypadH_B | kJoypadH_Start)) {
    g_dmap_list = false;
    sound_effect_2 = kDmap_Tick;
    return;
  }
  if (g_dmap_list_row >= n || rows[g_dmap_list_row].kind == kRow_Header)
    g_dmap_list_row = 1;
  uint8 dirs = Dmap_RepeatDirs();
  int step = dirs & kJoypadH_Up ? -1 : dirs & kJoypadH_Down ? 1 : 0;
  if (step) {
    int r = g_dmap_list_row + step;
    while (r >= 0 && r < n && rows[r].kind == kRow_Header)
      r += step;
    if (r >= 0 && r < n)
      g_dmap_list_row = r, sound_effect_2 = kDmap_Tick;
  }
  DmapRow row = rows[g_dmap_list_row];
  if (filtered_joypad_L & kJoypadL_A)
    Dmap_ListActivate(row, 1);
  else if (row.kind == kRow_Show && dirs & (kJoypadH_Left | kJoypadH_Right))
    Dmap_ListActivate(row, dirs & kJoypadH_Left ? -1 : 1);
}

// ---- Pin notes (M-5): an on-screen keyboard, so a gamepad can write them

enum { kKey_Case = 1, kKey_Erase, kKey_Remove, kKey_Done };
typedef struct DmapKey {
  uint8 row, col, width;  // units of the row
  char code;              // a character, or kKey_*
} DmapKey;

// The key that covers unit |col| of |row|.
static DmapKey Dmap_KeyAt(int row, int col) {
  static const char *const kLetters[3] = { "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "0123456789!?-" };
  static const DmapKey kRow3[] = { { 3, 0, 1, '.' }, { 3, 1, 1, ',' }, { 3, 2, 1, '\'' }, { 3, 3, 1, '(' }, { 3, 4, 1, ')' },
                                   { 3, 5, 4, ' ' }, { 3, 9, 2, kKey_Case }, { 3, 11, 2, kKey_Erase } };
  static const DmapKey kRow4[] = { { 4, 0, 6, kKey_Remove }, { 4, 6, 7, kKey_Done } };
  if (row < 3)
    return (DmapKey){ row, col, 1, kLetters[row][col] };
  const DmapKey *keys = row == 3 ? kRow3 : kRow4;
  int n = row == 3 ? countof(kRow3) : countof(kRow4);
  for (int i = 0; i < n - 1; i++)
    if (col < keys[i].col + keys[i].width)
      return keys[i];
  return keys[n - 1];
}

static char Dmap_KeyChar(char c) {
  return g_dmap_lower && c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static void Dmap_NoteInput(void) {
  ModernSlotData *d = ModernSlot_Data();
  char *note = d->notes[g_dmap_note];
  int len = (int)strlen(note);
  int press = 0;  // a key code
  if (filtered_joypad_H & kJoypadH_Start)
    press = kKey_Done;
  else if (filtered_joypad_H & kJoypadH_B)
    press = len ? kKey_Erase : kKey_Done;
  else if (filtered_joypad_H & kJoypadH_Y)
    press = kKey_Case;
  uint8 dirs = Dmap_RepeatDirs();
  DmapKey key = Dmap_KeyAt(g_dmap_key_row, g_dmap_key_col);
  if (dirs & kJoypadH_Left)
    g_dmap_key_col = Dmap_KeyAt(g_dmap_key_row, (key.col + kDmap_KeyUnits - 1) % kDmap_KeyUnits).col;
  else if (dirs & kJoypadH_Right)
    g_dmap_key_col = (key.col + key.width) % kDmap_KeyUnits;
  else if (dirs & kJoypadH_Up)
    g_dmap_key_row = (g_dmap_key_row + kDmap_KeyRows - 1) % kDmap_KeyRows;
  else if (dirs & kJoypadH_Down)
    g_dmap_key_row = (g_dmap_key_row + 1) % kDmap_KeyRows;
  if (dirs)
    sound_effect_2 = kDmap_Tick;
  if (!press && filtered_joypad_L & kJoypadL_A)
    press = Dmap_KeyAt(g_dmap_key_row, g_dmap_key_col).code;
  switch (press) {
  case 0:
    return;
  case kKey_Case:
    g_dmap_lower = !g_dmap_lower;
    break;
  case kKey_Erase:
    if (len)
      note[len - 1] = 0;
    break;
  case kKey_Remove:
    d->pins[g_dmap_note].used = 0;
    memset(note, 0, kModernSlot_NoteChars);
    g_dmap_note = -1;
    break;
  case kKey_Done:
    g_dmap_note = -1;
    break;
  default:
    if (len >= kModernSlot_NoteChars - 1) {
      sound_effect_1 = kDmap_Buzz;  // the note is full
      return;
    }
    note[len] = Dmap_KeyChar(press), note[len + 1] = 0;
    break;
  }
  sound_effect_2 = kDmap_Tick;
}

// Runs once per frame while the map is open. The game loop is held (A5).
bool DetailedMap_HoldsGame(void) {
  bool loaded = g_dmap_loaded;
  g_dmap_loaded = false;
  if (!detailmap_state)
    return false;
  // A zoom key counts as R or L, once.
  int zoom_key = g_dmap_zoom_key;
  g_dmap_zoom_key = 0;
  if (detailmap_state == kDetailedMap_Menu)
    return ModernMenu_HoldsGame();
  bool dungeon = detailmap_state == kDetailedMap_Dungeon;
  if (!(enhanced_features1 & kFeatures1_DetailedMap) || main_module_index != (dungeon ? 7 : 9)) {
    detailmap_state = 0;
    return false;
  }
  if (loaded) {
    // The slot's data too: the map holds the game, so no frame has read it yet.
    ModernSlot_Update();
    if (dungeon)
      DetailedDungeonMap_StartView();
    else
      Dmap_StartView();
  }
  g_dmap_clock++;
  if (dungeon) {
    DetailedDungeonMap_Input(zoom_key);
    return true;
  }
  if (DidPressButtonForMap()) {
    Dmap_Close();
    return true;
  }
  if (g_dmap_note >= 0) {
    Dmap_NoteInput();
    return true;
  }
  if (g_dmap_list) {
    Dmap_ListInput();
    return true;
  }
  if (filtered_joypad_H & kJoypadH_B) {
    Dmap_Close();
    return true;
  }
  if (filtered_joypad_H & kJoypadH_Start) {
    g_dmap_list = true, g_dmap_repeat = 0;
    sound_effect_2 = kDmap_Tick;
    return true;
  }
  // The other world: Select, or X when Select is the map button.
  bool other = Hud_XHoldsItem() ? (filtered_joypad_L & kJoypadL_X) : (filtered_joypad_H & kJoypadH_Select);
  if (other && Dmap_CanSwitchWorld()) {
    g_dmap_world ^= 1;
    Dmap_BuildWorld(g_dmap_world);
    sound_effect_2 = 32;
  }
  int step = g_dmap_step;
  if ((filtered_joypad_L & kJoypadL_R || zoom_key > 0) && g_dmap_step < kDmap_ZoomSteps - 1) {
    // From the whole world, zoom in on Link: the whole world view has no center of its own.
    if (g_dmap_step == 0 && Dmap_LinkIsHere())
      g_dmap_cx = link_x_coord + 8, g_dmap_cy = link_y_coord + 12;
    g_dmap_step++, sound_effect_2 = 32;
  }
  if ((filtered_joypad_L & kJoypadL_L || zoom_key < 0) && g_dmap_step > 0)
    g_dmap_step--, sound_effect_2 = 32;
  if (filtered_joypad_L & kJoypadL_A && g_dmap_step > 0) {
    int bird = Dmap_BirdPointAtCross();
    if (bird >= 0) {  // fast travel: the flute plays when the map closes
      FastTravel_Choose(bird);
      Dmap_Close();
      return true;
    }
    Dmap_PinAction();
  }
  if (filtered_joypad_H & kJoypadH_Y && Dmap_LinkIsHere()) {
    g_dmap_cx = link_x_coord + 8, g_dmap_cy = link_y_coord + 12;
    if (g_dmap_step == 0)
      g_dmap_step = 2;
  }
  if (g_dmap_step != step)
    ModernSlot_SetMapZoom(kMapZoom_World, g_dmap_step);
  // Zoom glides to its step, in equal ratios per frame.
  float target = Dmap_StepZoom(g_dmap_step);
  g_dmap_zoom = expf(logf(g_dmap_zoom) + (logf(target) - logf(g_dmap_zoom)) * 0.3f);
  if (fabsf(g_dmap_zoom / target - 1) < 0.01f)
    g_dmap_zoom = target;
  // The d-pad scrolls, faster while held.
  uint8 dirs = joypad1H_last & kJoypadH_AnyDir;
  g_dmap_hold = dirs ? g_dmap_hold + 1 : 0;
  float speed = (8 + (g_dmap_hold < 40 ? g_dmap_hold : 40) * 0.5f) / g_dmap_zoom;
  if (dirs) {
    // Scroll the cross: the view follows it, and stops at the world's edge (Dmap_Cross).
    // Without a scroll the wanted center stays put: zooming further in goes back to it.
    // The whole world has no cross and nothing to scroll.
    if (g_dmap_step == 0)
      Dmap_ClampView(target, &g_dmap_cx, &g_dmap_cy);
    else
      Dmap_Cross(&g_dmap_cx, &g_dmap_cy);
    if (dirs & kJoypadH_Left) g_dmap_cx -= speed;
    if (dirs & kJoypadH_Right) g_dmap_cx += speed;
    if (dirs & kJoypadH_Up) g_dmap_cy -= speed;
    if (dirs & kJoypadH_Down) g_dmap_cy += speed;
  }
  return true;
}

// ---- Drawing

void Dmap_Fill(DmapCanvas *cv, int x, int y, int w, int h, uint32 color, int alpha) {
  if (alpha >= 256) {  // solid: clip once
    int x0 = IntMax(x, cv->clip_x0), x1 = IntMin(x + w, cv->clip_x1);
    for (int j = IntMax(y, cv->clip_y0); j < IntMin(y + h, cv->clip_y1); j++)
      for (int i = x0; i < x1; i++)
        cv->px[j * cv->pitch + i] = color;
    return;
  }
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++)
      Dmap_Put(cv, i, j, color, alpha);
}

void Dmap_Disc(DmapCanvas *cv, float cx, float cy, float r, uint32 color, int alpha) {
  for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) {
    for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
      float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
      float cover = r + 0.5f - d;
      if (cover > 0)
        Dmap_Put(cv, x, y, color, cover >= 1 ? alpha : (int)(alpha * cover));
    }
  }
}

// The game's dialogue font: 8x16 characters, 2 bits per pixel, each with its own width.
static int Dmap_FontCode(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return 26 + c - 'a';
  if (c >= '0' && c <= '9') return 52 + c - '0';
  switch (c) {
  case '!': return 62;
  case '?': return 63;
  case '-': return 64;
  case '.': return 65;
  case ',': return 66;
  case '>': return 68;
  case '(': return 69;
  case ')': return 70;
  case '\'': return 81;
  case '<': return 90;
  case 1: return 91;  // the A button
  case 2: return 92;  // B
  case 3: return 93;  // X
  case 4: return 94;  // Y
  default: return 89;  // space
  }
}

// Characters that the game's font lacks.
static const char *const *Dmap_ExtraGlyph(char c) {
  static const char *const kPercent[] = {
    "........", ".11...1.", "1221.121", "1221.121", ".11.121.", "...121..", "...121..",
    "..121...", "..121...", ".121.11.", ".1211221", "121.1221", "11...11.", NULL };
  static const char *const kSlash[] = {
    ".......", "....11.", "...121.", "...121.", "..121..", "..121..", "..121..",
    ".121...", ".121...", ".121...", "121....", "121....", "11.....", NULL };
  static const char *const kColon[] = {
    "....", "....", "....", "....", ".22.", ".22.", "....", "....", "....", ".22.", ".22.", "....", NULL };
  return c == '%' ? kPercent : c == '/' ? kSlash : c == ':' ? kColon : NULL;
}

int Dmap_TextWidth(const char *s, int scale) {
  const uint8 *widths = FindIndexInMemblk(g_zenv.dialogue_font_blk, 1).ptr;
  int w = 0;
  for (; *s; s++)
    w += (*s == kDmap_DpadChar ? kDmap_DpadWidth : Dmap_ExtraGlyph(*s) ? (int)strlen(Dmap_ExtraGlyph(*s)[0])
                                                                        : widths[Dmap_FontCode(*s)]) * scale;
  return w;
}

int Dmap_Text(DmapCanvas *cv, int x, int y, const char *s, int scale, uint32 color) {
  const uint8 *font = FindIndexInMemblk(g_zenv.dialogue_font_blk, 0).ptr;
  const uint8 *widths = FindIndexInMemblk(g_zenv.dialogue_font_blk, 1).ptr;
  for (; *s; s++) {
    const char *const *extra = Dmap_ExtraGlyph(*s);
    if (extra) {  // drawn in the font's style: 2 is the color, 1 the dark edge
      for (int row = 0; extra[row]; row++)
        for (int col = 0; extra[row][col]; col++)
          if (extra[row][col] != '.')
            Dmap_Fill(cv, x + col * scale, y + row * scale, scale, scale,
                      extra[row][col] == '1' ? 0x101010 : color, extra[row][col] == '1' ? 200 : 256);
      x += (int)strlen(extra[0]) * scale;
      continue;
    }
    if (*s == kDmap_DpadChar) {  // a d-pad: the font's arrows are too small to read
      int u = scale, cx = x + 4 * u, cy = y + 9 * u;
      Dmap_Fill(cv, cx - 4 * u, cy - u, 9 * u, 3 * u, color, 256);
      Dmap_Fill(cv, cx - u, cy - 4 * u, 3 * u, 9 * u, color, 256);
      x += kDmap_DpadWidth * u;
      continue;
    }
    int c = Dmap_FontCode(*s), width = widths[c];
    int tile = (c & 0x70) * 2 + (c & 0xf);
    for (int half = 0; half < 2; half++) {
      const uint8 *t = font + (tile + half * 16) * 16;
      for (int row = 0; row < 8; row++) {
        uint16 bits = WORD(t[row * 2]);
        for (int col = 0; col < width; col++) {
          int v = (bits >> (7 - col) & 1) | (bits >> (15 - col) & 1) << 1;
          if (!v)
            continue;
          uint32 k = v == 1 ? 0x101010 : color;
          int alpha = v == 1 ? 200 : 256;
          for (int j = 0; j < scale; j++)
            for (int i = 0; i < scale; i++)
              Dmap_Put(cv, x + col * scale + i, y + (half * 8 + row) * scale + j, k, alpha);
        }
      }
    }
    x += width * scale;
  }
  return x;
}

// Draws an 8x8 tile of the map's sprite tiles (character 0x60 + i), with the sprite palette.
static void Dmap_IconTile(DmapCanvas *cv, int x, int y, int ch, int flags, int scale) {
  const uint8 *t = &g_dmap_icon_chr[((ch - 0x60) & 31) * 32];
  const uint32 *pal = &g_dmap_icon_pal[(flags >> 1 & 7) * 16];
  for (int r = 0; r < 8; r++) {
    int rr = (flags & 0x80) ? 7 - r : r;
    for (int c = 0; c < 8; c++) {
      int b = (flags & 0x40) ? c : 7 - c;
      int v = (t[rr * 2] >> b & 1) | (t[rr * 2 + 1] >> b & 1) << 1 | (t[16 + rr * 2] >> b & 1) << 2 |
              (t[16 + rr * 2 + 1] >> b & 1) << 3;
      if (v)
        Dmap_Fill(cv, x + c * scale, y + r * scale, scale, scale, pal[v], 256);
    }
  }
}

static void Dmap_Icon(DmapCanvas *cv, int cx, int cy, int ch, int flags, bool big, int scale) {
  int n = big ? 2 : 1, x = cx - n * 4 * scale, y = cy - n * 4 * scale;
  for (int j = 0; j < n; j++) {
    for (int i = 0; i < n; i++) {
      int ii = (flags & 0x40) ? n - 1 - i : i, jj = (flags & 0x80) ? n - 1 - j : j;
      Dmap_IconTile(cv, x + i * 8 * scale, y + j * 8 * scale, ch + ii + jj * 16, flags, scale);
    }
  }
}

// The world picture inside the map space: the full picture (sharp) when a world pixel covers
// an output pixel or more, else the box-filtered picture closest to the zoom, blended.
static void Dmap_DrawWorld(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  DmapWorld *w = &g_dmap[g_dmap_world];
  float z = g_dmap_zoom, left = g_dmap_vx - mw / z * 0.5f, top = g_dmap_vy - mh / z * 0.5f;
  static int32 col_pos[4096];
  int level = -1;
  for (int l = 0; l < kDmap_Mips && (2 << l) <= 1.3f / z; l++)
    level = l;
  if (mw > 4096)
    mw = 4096;
  for (int x = 0; level >= 0 && x < mw; x++)
    col_pos[x] = (int32)((left + (x + 0.5f) / z) / (2 << level) * 256 - 128);
  for (int y = 0; y < mh; y++) {
    uint32 *dst = &cv->px[(my + y) * cv->pitch + mx];
    float wy = top + (y + 0.5f) / z;
    if (wy < 0 || wy >= kDmap_World) {
      for (int x = 0; x < mw; x++)
        dst[x] = 0x0a0d12;
      continue;
    }
    if (level < 0) {
      int iy = (int)wy;
      const uint8 *row = &w->index[iy * kDmap_World];
      for (int x = 0; x < mw; x++) {
        float wx = left + (x + 0.5f) / z;
        if (wx < 0 || wx >= kDmap_World) {
          dst[x] = 0x0a0d12;
          continue;
        }
        int ix = (int)wx;
        dst[x] = w->pal[(iy >> 9) * 8 + (ix >> 9)][row[ix]];
      }
      continue;
    }
    int n = kDmap_World >> (level + 1), texel = 2 << level;
    const uint32 *mip = w->mip[level];
    float ty = wy / texel - 0.5f;
    int y0 = (int)floorf(ty), y1 = y0 + 1;
    int fy = (int)((ty - y0) * 256);
    y0 = y0 < 0 ? 0 : y0, y1 = y1 >= n ? n - 1 : y1;
    const uint32 *r0 = &mip[y0 * n], *r1 = &mip[y1 * n];
    for (int x = 0; x < mw; x++) {
      int32 p = col_pos[x];
      if (p < -128 || p >= n * 256 + 128) {
        dst[x] = 0x0a0d12;
        continue;
      }
      int x0 = p >> 8, fx = p & 255, x1 = x0 + 1;
      x0 = x0 < 0 ? 0 : x0 >= n ? n - 1 : x0, x1 = x1 >= n ? n - 1 : x1;
      uint32 a = r0[x0], b = r0[x1], c = r1[x0], d = r1[x1];
      uint32 ab_rb = ((a & 0xff00ff) * (256 - fx) + (b & 0xff00ff) * fx) >> 8 & 0xff00ff;
      uint32 ab_g = ((a & 0xff00) * (256 - fx) + (b & 0xff00) * fx) >> 8 & 0xff00;
      uint32 cd_rb = ((c & 0xff00ff) * (256 - fx) + (d & 0xff00ff) * fx) >> 8 & 0xff00ff;
      uint32 cd_g = ((c & 0xff00) * (256 - fx) + (d & 0xff00) * fx) >> 8 & 0xff00;
      dst[x] = ((ab_rb * (256 - fy) + cd_rb * fy) >> 8 & 0xff00ff) | ((ab_g * (256 - fy) + cd_g * fy) >> 8 & 0xff00);
    }
  }
}

static void Dmap_WorldToScreen(float wx, float wy, int mx, int my, int mw, int mh, float *sx, float *sy) {
  *sx = mx + mw * 0.5f + (wx - g_dmap_vx) * g_dmap_zoom;
  *sy = my + mh * 0.5f + (wy - g_dmap_vy) * g_dmap_zoom;
}

void Dmap_LinkMark(DmapCanvas *cv, float sx, float sy, uint32 clock) {
  float pulse = (clock % 40) / 40.0f;
  Dmap_Disc(cv, sx, sy, 12 + pulse * 18, 0xffffff, (int)(120 * (1 - pulse)));
  Dmap_Disc(cv, sx, sy + 2, 12, 0x000000, 120);
  Dmap_Disc(cv, sx, sy, 12, 0xffffff, 256);
  Dmap_Disc(cv, sx, sy, 9, 0x28a848, 256);
  // A notch toward where Link faces.
  static const int8 kDir[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
  const int8 *d = kDir[(link_direction_facing >> 1) & 3];
  Dmap_Disc(cv, sx + d[0] * 16, sy + d[1] * 16, 5, 0xffffff, 256);
}

static void Dmap_DrawLink(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  float sx, sy;
  Dmap_WorldToScreen(link_x_coord + 8, link_y_coord + 12, mx, my, mw, mh, &sx, &sy);
  Dmap_LinkMark(cv, sx, sy, g_dmap_clock);
}

static void Dmap_DrawGoals(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  uint16 xs[7], ys[7], infos[7];
  uint8 numbers[7];
  int n = WorldMap_GoalMarkers(g_dmap_world, xs, ys, infos, numbers);
  for (int i = 0; i < n; i++) {
    float sx, sy;
    Dmap_WorldToScreen(xs[i], ys[i], mx, my, mw, mh, &sx, &sy);
    uint8 ch = infos[i] >> 8, flags = infos[i] & 0xff;
    bool big = ch != 0;
    if (!big) {  // the red X, as the mode 7 map animates it
      static const uint8 kX[4] = { 0x68, 0x69, 0x78, 0x69 };
      ch = kX[g_dmap_clock >> 3 & 3], flags = 0x32;
    }
    float pulse = (g_dmap_clock % 60) / 60.0f;
    Dmap_Disc(cv, sx, sy, 20 + pulse * 20, 0xfff0a0, (int)(110 * (1 - pulse)));
    Dmap_Icon(cv, (int)sx, (int)sy, ch, flags, big, kDmap_IconScale);
    if (numbers[i])  // the crystal's number, which the mode 7 map shows in turn with the icon
      Dmap_Icon(cv, (int)sx + 10 * kDmap_IconScale, (int)sy + 6 * kDmap_IconScale, numbers[i], 0x32, false, kDmap_IconScale);
  }
}

// Fog: land the player has not seen is dark and grey. Its edge is soft: the fog of the four
// nearest cells is blended.
static void Dmap_DrawFog(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  const ModernSlotData *d = ModernSlot_Data();
  float z = g_dmap_zoom, left = g_dmap_vx - mw / z * 0.5f, top = g_dmap_vy - mh / z * 0.5f;
  static int16 col_cell[4096];
  static uint8 col_frac[4096];
  mw = IntMin(mw, 4096);
  for (int x = 0; x < mw; x++) {
    float f = (left + (x + 0.5f) / z) / kDmap_FogCell - 0.5f;
    int c = (int)floorf(f);
    col_cell[x] = c, col_frac[x] = (uint8)((f - c) * 255);
  }
  for (int y = 0; y < mh; y++) {
    float f = (top + (y + 0.5f) / z) / kDmap_FogCell - 0.5f;
    int cy = (int)floorf(f), ty = (int)((f - cy) * 256);
    uint32 *dst = &cv->px[(my + y) * cv->pitch + mx];
    int last = INT32_MIN, a = 0, b = 0, c = 0, e = 0;
    for (int x = 0; x < mw; x++) {
      int cx = col_cell[x];
      if (cx != last) {
        last = cx;
        a = Dmap_Visited(d, g_dmap_world, cx, cy) ? 0 : 256;
        b = Dmap_Visited(d, g_dmap_world, cx + 1, cy) ? 0 : 256;
        c = Dmap_Visited(d, g_dmap_world, cx, cy + 1) ? 0 : 256;
        e = Dmap_Visited(d, g_dmap_world, cx + 1, cy + 1) ? 0 : 256;
      }
      if ((a | b | c | e) == 0)
        continue;
      int tx = col_frac[x];
      int up = a + ((b - a) * tx >> 8), down = c + ((e - c) * tx >> 8);
      int fog = up + ((down - up) * ty >> 8);
      uint32 k = dst[x];
      int r = k >> 16 & 255, g = k >> 8 & 255, bl = k & 255;
      int grey = (r * 77 + g * 150 + bl * 29) >> 8;
      r += ((grey * 105 >> 8) + 16 - r) * fog >> 8;
      g += ((grey * 110 >> 8) + 20 - g) * fog >> 8;
      bl += ((grey * 125 >> 8) + 34 - bl) * fog >> 8;
      dst[x] = r << 16 | g << 8 | bl;
    }
  }
}

// The trail: where Link went, newest brightest. Points far apart (a door, a warp) are not joined.
static void Dmap_DrawTrail(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  const ModernSlotData *d = ModernSlot_Data();
  int n = d->trail_count, N = kModernSlot_TrailPoints;
  float px = 0, py = 0;
  int pwx = 0, pwy = 0;
  bool have = false;
  for (int k = 0; k < n; k++) {
    int i = (d->trail_head - n + k + N) % N;
    if (d->trail_world[i] != g_dmap_world) {
      have = false;
      continue;
    }
    float sx, sy;
    Dmap_WorldToScreen(d->trail_x[i], d->trail_y[i], mx, my, mw, mh, &sx, &sy);
    int alpha = 40 + 170 * (k + 1) / n;
    if (have && abs(d->trail_x[i] - pwx) + abs(d->trail_y[i] - pwy) < kDmap_TrailGap) {
      int steps = (int)(hypotf(sx - px, sy - py) / 8);
      for (int j = 1; j < steps; j++)
        Dmap_Disc(cv, px + (sx - px) * j / steps, py + (sy - py) * j / steps, 1.6f, 0xfff0b0, alpha * 3 / 4);
    }
    Dmap_Disc(cv, sx, sy, 2.6f, 0xfff0b0, alpha);
    px = sx, py = sy, pwx = d->trail_x[i], pwy = d->trail_y[i], have = true;
  }
}

// Small pictures, drawn as blocks of |scale| pixels: '.' is clear, 'K' the dark edge.
static const char *const kDmap_HeartPic[] = {
  ".KK...KK.", "KRRK.KRRK", "KRWRKRRRK", "KRRRRRRRK", ".KRRRRRK.", "..KRRRK..", "...KRK...", "....K....", NULL };
static const char *const kDmap_ChestPic[] = {
  ".KKKKKKK.", "KBBBBBBBK", "KBBBBBBBK", "KGGGYGGGK", "KBBBYBBBK", "KBBBBBBBK", "KBBBBBBBK", ".KKKKKKK.", NULL };
static const char *const kDmap_HolePic[] = {
  "..KKKKK..", ".KDDDDDK.", "KDNNNNNDK", "KDNNNNNDK", "KDNNNNNDK", ".KDNNNDK.", "..KKKKK..", NULL };
static const char *const kDmap_KeyPic[] = {
  "..KKK....", ".KOOOK...", ".KO.OK...", ".KOOOK...", "..KOK....", "..KOOK...", "..KOK....", "..KOOK...", "..KKK....", NULL };
static const char *const kDmap_DoorPic[] = {
  "..KKKKK..", ".KWWWWWK.", "KWNNNNNWK", "KWNNNNNWK", "KWNNNNNWK", "KWNNNNNWK", "KKKKKKKKK", NULL };
static const char *const kDmap_PinPic[] = {
  "..KKKKK..", ".KPPPPPK.", "KPPWPPPPK", "KPPPPPPPK", "KPPPPPPPK", ".KPPPPPK.", "..KPPPK..", "...KPK...", "....K....", NULL };
const char *const *const kDmap_GroupPics[kSecretGroups] = {
  kDmap_HeartPic, kDmap_ChestPic, kDmap_HolePic, kDmap_KeyPic };

static uint32 Dmap_PicColor(char c) {
  switch (c) {
  case 'W': return 0xffffff;
  case 'R': return 0xe83858;  // heart
  case 'B': return 0x9c5c2c;  // chest wood
  case 'G': return 0xe0b040;  // chest band
  case 'Y': return 0xfff0a0;  // lock
  case 'D': return 0x8a6a3a;  // hole rim
  case 'N': return 0x1a1418;  // hole, doorway
  case 'O': return 0xf0c838;  // key
  case 'P': return 0xe02828;  // pin
  default: return 0x101010;   // K: the edge
  }
}

void Dmap_Pic(DmapCanvas *cv, const char *const *pic, int cx, int cy, int scale, bool grey, int alpha) {
  int w = (int)strlen(pic[0]), h = 0;
  while (pic[h])
    h++;
  int x0 = cx - w * scale / 2, y0 = cy - h * scale / 2;
  for (int r = 0; r < h; r++) {
    for (int c = 0; c < w; c++) {
      if (pic[r][c] == '.')
        continue;
      uint32 k = Dmap_PicColor(pic[r][c]);
      if (grey) {
        int g = (((k >> 16 & 255) * 77 + (k >> 8 & 255) * 150 + (k & 255) * 29) >> 8) * 3 / 4 + 40;
        k = g << 16 | g << 8 | g;
      }
      Dmap_Fill(cv, x0 + c * scale, y0 + r * scale, scale, scale, k, alpha);
    }
  }
}

void Dmap_Plate(DmapCanvas *cv, int x, int y, const char *text, int scale, uint32 color) {
  int w = Dmap_TextWidth(text, scale) + 6 * scale, h = 14 * scale;
  Dmap_Fill(cv, x, y, w, h, 0x0a0d12, 200);
  Dmap_Text(cv, x + 3 * scale, y - scale / 2, text, scale, color);
}

// The secrets of the world shown. Outdoors, each found secret is drawn where it is; with
// MapAllSecrets the rest are drawn grey. Secrets in caves and dungeons are counted at their door.
// Each area says how many secrets are left in it (no spoilers by default).
// The map list can hide groups, and with MapAllSecrets show only those left or found.
static void Dmap_DrawSecrets(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  enum { kMaxPlaces = 160 };
  struct { uint16 x, y, found, total; } places[kMaxPlaces];
  int np = 0, left[64] = { 0 };
  bool all = (enhanced_features1 & kFeatures1_MapAllSecrets) != 0;
  int show = all ? ModernSlot_Data()->map_show : kMapShow_Found;
  int scale = g_dmap_zoom < 0.4f ? 2 : 3;
  int n = Secrets_Count();
  for (int i = 0; i < n; i++) {
    const Secret *sc = Secrets_Get(i);
    if (sc->map_world != g_dmap_world || !DetailedMap_GroupShown(sc->group))
      continue;
    bool found = Secrets_IsFound(i);
    if (!found)
      left[Dmap_Parent((sc->map_y >> 9 & 7) * 8 + (sc->map_x >> 9 & 7))]++;
    if (sc->indoors || sc->where >= 0x80) {
      int j = 0;
      while (j < np && (places[j].x != sc->map_x || places[j].y != sc->map_y))
        j++;
      if (j == np && np < kMaxPlaces)
        places[np].x = sc->map_x, places[np].y = sc->map_y, places[np].found = places[np].total = 0, np++;
      if (j < np)
        places[j].total++, places[j].found += found;
      continue;
    }
    if (DetailedMap_MarkShown(sc->group, found)) {
      float sx, sy;
      Dmap_WorldToScreen(sc->x, sc->y, mx, my, mw, mh, &sx, &sy);
      Dmap_Pic(cv, kDmap_GroupPics[sc->group], (int)sx, (int)sy, scale, !found, found ? 256 : 200);
    }
  }
  for (int j = 0; j < np; j++) {
    bool shown = show == kMapShow_Left ? places[j].found < places[j].total
               : show == kMapShow_Found ? places[j].found > 0 : true;
    if (!shown)
      continue;
    float sx, sy;
    Dmap_WorldToScreen(places[j].x, places[j].y, mx, my, mw, mh, &sx, &sy);
    Dmap_Pic(cv, kDmap_DoorPic, (int)sx, (int)sy, scale, false, 256);
    char text[16];
    if (all)
      snprintf(text, sizeof(text), "%d/%d", places[j].found, places[j].total);
    else
      snprintf(text, sizeof(text), "%d", places[j].found);
    Dmap_Plate(cv, (int)sx + 5 * scale, (int)sy - 7, text, 1, places[j].found == places[j].total ? 0xa0f0a0 : 0xf8e8b0);
  }
  for (int a = 0; a < 64; a++) {
    if (!left[a] || Dmap_Parent(a) != a)
      continue;
    float sx, sy;
    Dmap_WorldToScreen((a & 7) * 512, (a >> 3) * 512, mx, my, mw, mh, &sx, &sy);
    char text[16];
    snprintf(text, sizeof(text), g_dmap_zoom < 0.4f ? "%d" : "%d left", left[a]);
    Dmap_Plate(cv, (int)sx + 6, (int)sy + 6, text, 1, 0xf8e8b0);
  }
}

// Pins, and their notes when zoomed in. The pin whose note is being written always shows it.
static void Dmap_DrawPins(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  const ModernSlotData *d = ModernSlot_Data();
  for (int i = 0; i < kModernSlot_Pins && !(d->map_hide & kMapHide_Pins); i++) {
    const ModernPin *p = &d->pins[i];
    if (!p->used || p->world != g_dmap_world)
      continue;
    float sx, sy;
    Dmap_WorldToScreen(p->x, p->y, mx, my, mw, mh, &sx, &sy);
    if (i == g_dmap_note) {
      float pulse = (g_dmap_clock % 40) / 40.0f;
      Dmap_Disc(cv, sx, sy - 13, 16 + pulse * 14, 0xffffff, (int)(140 * (1 - pulse)));
    }
    Dmap_Pic(cv, kDmap_PinPic, (int)sx, (int)sy - 13, 3, false, 256);  // the point on the place
    if (d->notes[i][0] && (g_dmap_zoom >= 0.49f || i == g_dmap_note)) {
      int scale = g_dmap_zoom >= 0.99f || i == g_dmap_note ? 2 : 1;
      Dmap_Plate(cv, (int)sx + 16, (int)sy - 13 - 7 * scale, d->notes[i], scale, 0xf8e8b0);
    }
  }
  if (g_dmap_step > 0) {  // the place A pins: the cross
    float wx, wy, sx, sy;
    Dmap_Cross(&wx, &wy);
    Dmap_WorldToScreen(wx, wy, mx, my, mw, mh, &sx, &sy);
    int cx = (int)sx, cy = (int)sy;
    Dmap_Fill(cv, cx - 9, cy - 2, 19, 5, 0x101010, 160);
    Dmap_Fill(cv, cx - 2, cy - 9, 5, 19, 0x101010, 160);
    Dmap_Fill(cv, cx - 8, cy - 1, 17, 3, 0xffffff, 230);
    Dmap_Fill(cv, cx - 1, cy - 8, 3, 17, 0xffffff, 230);
  }
}

// Fast travel: a blue disc with the number of each bird point, as on the bird map, and its name
// when zoomed in or under the cross. A Dark World point that is not open yet is grey.
static void Dmap_DrawBirdPoints(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  if (!Dmap_ShowsBirdPoints())
    return;
  int at = Dmap_BirdPointAtCross(), under = Dmap_BirdPointUnderCross(true);
  for (int k = 0; k < kFastTravel_Points; k++) {
    int x, y;
    const char *name;
    FastTravel_Point(g_dmap_world, k, &x, &y, &name);
    bool open = FastTravel_PointOpen(g_dmap_world, k);
    float sx, sy;
    Dmap_WorldToScreen(x, y, mx, my, mw, mh, &sx, &sy);
    if (k == at) {
      float pulse = (g_dmap_clock % 40) / 40.0f;
      Dmap_Disc(cv, sx, sy, 14 + pulse * 16, 0xffffff, (int)(150 * (1 - pulse)));
    }
    Dmap_Disc(cv, sx, sy + 2, 13, 0x000000, 120);
    Dmap_Disc(cv, sx, sy, 13, open ? 0xffffff : 0xa0a0a0, 256);
    Dmap_Disc(cv, sx, sy, 10, !open ? 0x505050 : k == at ? 0x2878f0 : 0x2050b0, 256);
    char num[2] = { (char)('1' + k), 0 };
    Dmap_Text(cv, (int)sx - Dmap_TextWidth(num, 1) / 2, (int)sy - 8, num, 1, open ? 0xffffff : 0xb0b0b0);
    if (g_dmap_zoom >= 0.49f || k == under) {
      char closed[48];
      snprintf(closed, sizeof(closed), "%s: go there first", name);
      Dmap_Plate(cv, (int)sx + 17, (int)sy - 7, open ? name : closed, 1, open ? 0xc8e0ff : 0xc0c0c0);
    }
  }
}

void Dmap_DrawCounts(DmapCanvas *cv, int right, int y, const int *found, const int *total) {
  int all = 0, n = 0;
  for (int g = 0; g < kSecretGroups; g++)
    all += found[g], n += total[g];
  int fs = kDmap_FontScale;
  char text[24];
  snprintf(text, sizeof(text), "%d%%", n ? all * 100 / n : 0);
  int x = right - Dmap_TextWidth(text, fs);
  Dmap_Text(cv, x, y, text, fs, 0xf8e8b0);
  for (int g = kSecretGroups - 1; g >= 0; g--) {
    snprintf(text, sizeof(text), "%d/%d", found[g], total[g]);
    x -= Dmap_TextWidth(text, fs) + 28;
    bool shown = DetailedMap_GroupShown(g);
    Dmap_Text(cv, x, y, text, fs, !shown ? 0x707070 : found[g] == total[g] ? 0xa0f0a0 : 0xe0e0e0);
    Dmap_Pic(cv, kDmap_GroupPics[g], x - 20, y + 7 * fs, 3, !shown, 256);  // 27 pixels wide
    x -= 34;
  }
}

// The header's count of secrets found in both worlds, right-aligned at |right|.
static void Dmap_DrawTotals(DmapCanvas *cv, int right, int y) {
  int n = Secrets_Count(), found[kSecretGroups] = { 0 }, total[kSecretGroups] = { 0 };
  for (int i = 0; i < n; i++) {
    const Secret *sc = Secrets_Get(i);
    total[sc->group]++, found[sc->group] += Secrets_IsFound(i);
  }
  Dmap_DrawCounts(cv, right, y, found, total);
}

void Dmap_DrawHint(DmapCanvas *cv, const char *hint) {
  int w = Dmap_TextWidth(hint, kDmap_FontScale);
  Dmap_Text(cv, (cv->w - w) / 2, cv->h - kDmap_Bottom + 4, hint, kDmap_FontScale, 0xe0e0e0);
}

void Dmap_CheckMark(DmapCanvas *cv, int x, int y, int u, uint32 color) {
  static const char *const kCheck[] = { ".......11", "......11.", "11...11..", ".11.11...", "..111....", "...1.....", NULL };
  for (int r = 0; kCheck[r]; r++)
    for (int c = 0; kCheck[r][c]; c++)
      if (kCheck[r][c] == '1')
        Dmap_Fill(cv, x + c * u, y + r * u, u, u, color, 256);
}

// The map list: what the maps show, then the places with their counts. It scrolls with the
// row chosen.
static void Dmap_DrawList(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  DmapRow rows[kDmap_MaxRows];
  int n = Dmap_ListRows(rows);
  const ModernSlotData *d = ModernSlot_Data();
  int fs = kDmap_FontScale, row_h = 17 * fs;
  int pw = mw < 640 ? mw : 600, ph = mh - 16;
  int px = mx + mw - pw - 8, py = my + 8;
  Dmap_Fill(cv, px, py, pw, ph, 0x0a0d12, 230);
  Dmap_Fill(cv, px, py, pw, 3, 0xc8a050, 256);
  Dmap_Fill(cv, px, py + ph - 3, pw, 3, 0xc8a050, 256);
  Dmap_Text(cv, px + 20, py + 12, "Checklist", fs, 0xf8e8b0);
  int list_y = py + 56, visible = (ph - 64) / row_h;
  if (g_dmap_list_row < g_dmap_list_top + 1)
    g_dmap_list_top = g_dmap_list_row > 0 && rows[g_dmap_list_row - 1].kind == kRow_Header ? g_dmap_list_row - 1 : g_dmap_list_row;
  if (g_dmap_list_row >= g_dmap_list_top + visible)
    g_dmap_list_top = g_dmap_list_row - visible + 1;
  if (g_dmap_list_top < 0 || n <= visible)
    g_dmap_list_top = 0;
  int right = px + pw - 20;
  for (int i = g_dmap_list_top; i < n && i < g_dmap_list_top + visible; i++) {
    DmapRow row = rows[i];
    int y = list_y + (i - g_dmap_list_top) * row_h, ty = y + 1;
    if (row.kind == kRow_Header) {
      Dmap_Text(cv, px + 20, ty + 4, row.arg ? "Places" : "On the map", fs, 0xc8a050);
      Dmap_Fill(cv, px + 20, y + row_h - 3, pw - 40, 2, 0xc8a050, 120);
      continue;
    }
    if (i == g_dmap_list_row) {
      Dmap_Fill(cv, px + 8, y, pw - 16, row_h, 0x2c3850, 256);
      Dmap_Fill(cv, px + 8, y, 5, row_h, 0xf8e8b0, 256);
    }
    char text[24];
    int found, total;
    switch (row.kind) {
    case kRow_Group: {
      bool on = !(d->map_hide & (1 << row.arg));
      Dmap_Pic(cv, kDmap_GroupPics[row.arg], px + 40, y + row_h / 2, 3, !on, 256);
      Dmap_Text(cv, px + 64, ty, kDmap_GroupNames[row.arg], fs, on ? 0xe0e0e0 : 0x808080);
      Dmap_RowCount(row, &found, &total);
      snprintf(text, sizeof(text), "%d/%d", found, total);
      Dmap_Text(cv, right - 40 - Dmap_TextWidth(text, fs), ty, text, fs, !on ? 0x808080 : found == total ? 0xa0f0a0 : 0xe0e0e0);
      Dmap_Fill(cv, right - 26, y + 6, 26, 26, 0x101010, 256);
      Dmap_Fill(cv, right - 23, y + 9, 20, 20, on ? 0xc8a050 : 0x2a3040, 256);
      if (on)
        Dmap_CheckMark(cv, right - 22, y + 13, 2, 0x101010);
      break;
    }
    case kRow_Layer: {
      bool on = !(d->map_hide & kDmap_LayerBits[row.arg]);
      Dmap_Text(cv, px + 64, ty, kDmap_LayerNames[row.arg], fs, on ? 0xe0e0e0 : 0x808080);
      if (row.arg == 2)
        Dmap_Pic(cv, kDmap_PinPic, px + 40, y + row_h / 2, 3, !on, 256);
      else if (row.arg == 1)
        Dmap_Disc(cv, px + 40, y + row_h / 2, 6, on ? 0xfff0b0 : 0x808080, 256);
      else
        Dmap_Fill(cv, px + 29, y + 7, 22, 20, on ? 0x606a80 : 0x404040, 256);
      Dmap_Fill(cv, right - 26, y + 6, 26, 26, 0x101010, 256);
      Dmap_Fill(cv, right - 23, y + 9, 20, 20, on ? 0xc8a050 : 0x2a3040, 256);
      if (on)
        Dmap_CheckMark(cv, right - 22, y + 13, 2, 0x101010);
      break;
    }
    case kRow_Show:
      Dmap_Text(cv, px + 64, ty, "Show", fs, 0xe0e0e0);
      snprintf(text, sizeof(text), "< %s >", kDmap_ShowNames[d->map_show % kMapShow_Count]);
      Dmap_Text(cv, right - Dmap_TextWidth(text, fs), ty, text, fs, 0xf8e8b0);
      break;
    case kRow_World:
    case kRow_Dungeon:
      if (row.kind == kRow_World) {  // a globe in the world's colors
        Dmap_Disc(cv, px + 40, y + row_h / 2, 11, 0x101010, 256);
        Dmap_Disc(cv, px + 40, y + row_h / 2, 9, row.arg ? 0x7850a0 : 0x3878d0, 256);
        Dmap_Disc(cv, px + 37, y + row_h / 2 - 2, 4, row.arg ? 0xa08048 : 0x58b048, 256);
      } else {
        Dmap_Pic(cv, kDmap_DoorPic, px + 40, y + row_h / 2, 3, false, 256);
      }
      Dmap_Text(cv, px + 64, ty, row.kind == kRow_World ? (row.arg ? "Dark World" : "Light World") : kDmap_DungeonNames[row.arg],
                fs, 0xe0e0e0);
      Dmap_RowCount(row, &found, &total);
      snprintf(text, sizeof(text), "%d/%d", found, total);
      Dmap_Text(cv, right - 40 - Dmap_TextWidth(text, fs), ty, text, fs,
                !total ? 0x808080 : found == total ? 0xa0f0a0 : 0xe0e0e0);
      if (total && found == total)
        Dmap_CheckMark(cv, right - 24, y + 11, 3, 0xa0f0a0);
      break;
    }
  }
  // Marks that more rows are above or below.
  for (int k = 0; k < 2; k++) {
    bool more = k ? g_dmap_list_top + visible < n : g_dmap_list_top > 0;
    int ay = k ? list_y + visible * row_h + 2 : list_y - 12, cx = px + pw / 2;
    for (int j = 0; more && j < 8; j++)
      Dmap_Fill(cv, cx - (k ? 8 - j : j) , ay + j, (k ? 8 - j : j) * 2 + 1, 1, 0xc8a050, 256);
  }
}

// The keyboard of pin notes, at the bottom of the map space, and the note as it is written.
static void Dmap_DrawKeyboard(DmapCanvas *cv, int mx, int my, int mw, int mh) {
  const char *note = ModernSlot_Data()->notes[g_dmap_note];
  int fs = kDmap_FontScale, kw = 50, kh = 42, gap = 6;
  int bw = kDmap_KeyUnits * (kw + gap) - gap + 40, bh = 96 + kDmap_KeyRows * (kh + gap);
  int bx = mx + (mw - bw) / 2, by = my + mh - bh - 8;
  Dmap_Fill(cv, bx, by, bw, bh, 0x0a0d12, 235);
  Dmap_Fill(cv, bx, by, bw, 3, 0xc8a050, 256);
  Dmap_Text(cv, bx + 20, by + 10, "Pin note", fs, 0xf8e8b0);
  char count[16];
  snprintf(count, sizeof(count), "%d/%d", (int)strlen(note), kModernSlot_NoteChars - 1);
  Dmap_Text(cv, bx + bw - 20 - Dmap_TextWidth(count, fs), by + 10, count, fs, 0x808890);
  Dmap_Fill(cv, bx + 20, by + 44, bw - 40, 40, 0x1c2230, 256);
  int end = Dmap_Text(cv, bx + 28, by + 46, note, fs, 0xffffff);
  if (g_dmap_clock & 16)
    Dmap_Fill(cv, end + 2, by + 50, 3, 28, 0xf8e8b0, 256);
  for (int row = 0; row < kDmap_KeyRows; row++) {
    for (int col = 0; col < kDmap_KeyUnits; ) {
      DmapKey key = Dmap_KeyAt(row, col);
      bool chosen = row == g_dmap_key_row && key.col == Dmap_KeyAt(g_dmap_key_row, g_dmap_key_col).col;
      int x = bx + 20 + key.col * (kw + gap), y = by + 92 + row * (kh + gap), w = key.width * (kw + gap) - gap;
      Dmap_Fill(cv, x, y, w, kh, chosen ? 0xc8a050 : 0x2a3040, 256);
      char label[16] = { 0 };
      switch (key.code) {
      case ' ': strcpy(label, "Space"); break;
      case kKey_Case: strcpy(label, g_dmap_lower ? "ABC" : "abc"); break;
      case kKey_Erase: strcpy(label, "Erase"); break;
      case kKey_Remove: strcpy(label, "Remove pin"); break;
      case kKey_Done: strcpy(label, "Done"); break;
      default: label[0] = Dmap_KeyChar(key.code); break;
      }
      Dmap_Text(cv, x + (w - Dmap_TextWidth(label, fs)) / 2, y + 5, label, fs, chosen ? 0x101010 : 0xe0e0e0);
      col = key.col + key.width;
    }
  }
}

void DetailedMap_Draw(uint8 *pixels, int pitch, int width, int height) {
  DmapCanvas cv = { (uint32 *)pixels, pitch / 4, width, height, 0, 0, width, height };
  if (ModernFiles_IsOpen()) {
    ModernFiles_Draw(&cv);
    return;
  }
  if (detailmap_state == kDetailedMap_Menu) {
    ModernMenu_Draw(&cv);
    return;
  }
  if (detailmap_state == kDetailedMap_Dungeon) {
    DetailedDungeonMap_Draw(&cv);
    return;
  }
  int fs = kDmap_FontScale;
  int top = kDmap_Top, bottom = kDmap_Bottom, side = kDmap_Side;
  int mx = side, my = top, mw = width - side * 2, mh = height - top - bottom;
  bool first = g_dmap_map_w == 0;
  g_dmap_map_w = mw, g_dmap_map_h = mh;
  if (first)
    g_dmap_zoom = Dmap_StepZoom(g_dmap_step);
  g_dmap_vx = g_dmap_cx, g_dmap_vy = g_dmap_cy;
  Dmap_ClampView(g_dmap_zoom, &g_dmap_vx, &g_dmap_vy);
  Dmap_Fill(&cv, 0, 0, width, height, kDmap_Frame, 256);
  if (!g_dmap[g_dmap_world].index)
    return;
  uint8 hide = ModernSlot_Data()->map_hide;
  Dmap_DrawWorld(&cv, mx, my, mw, mh);
  if (!(hide & kMapHide_Fog))
    Dmap_DrawFog(&cv, mx, my, mw, mh);
  // The edge of the world.
  float x0, y0, x1, y1;
  Dmap_WorldToScreen(0, 0, mx, my, mw, mh, &x0, &y0);
  Dmap_WorldToScreen(kDmap_World, kDmap_World, mx, my, mw, mh, &x1, &y1);
  cv.clip_x0 = mx, cv.clip_y0 = my, cv.clip_x1 = mx + mw, cv.clip_y1 = my + mh;
  Dmap_Fill(&cv, (int)x0 - 3, (int)y0 - 3, (int)(x1 - x0) + 6, 3, 0xc8a050, 256);
  Dmap_Fill(&cv, (int)x0 - 3, (int)y1, (int)(x1 - x0) + 6, 3, 0xc8a050, 256);
  Dmap_Fill(&cv, (int)x0 - 3, (int)y0, 3, (int)(y1 - y0), 0xc8a050, 256);
  Dmap_Fill(&cv, (int)x1, (int)y0, 3, (int)(y1 - y0), 0xc8a050, 256);
  if (!(hide & kMapHide_Trail))
    Dmap_DrawTrail(&cv, mx, my, mw, mh);
  Dmap_DrawSecrets(&cv, mx, my, mw, mh);
  Dmap_DrawGoals(&cv, mx, my, mw, mh);
  Dmap_DrawBirdPoints(&cv, mx, my, mw, mh);
  Dmap_DrawPins(&cv, mx, my, mw, mh);
  if (Dmap_LinkIsHere())
    Dmap_DrawLink(&cv, mx, my, mw, mh);
  if (g_dmap_list)
    Dmap_DrawList(&cv, mx, my, mw, mh);
  if (g_dmap_note >= 0)
    Dmap_DrawKeyboard(&cv, mx, my, mw, mh);
  cv.clip_x0 = 0, cv.clip_y0 = 0, cv.clip_x1 = width, cv.clip_y1 = height;
  // The title and the buttons.
  Dmap_Text(&cv, side, kDmap_TitleY, g_dmap_world ? "Dark World" : "Light World", fs, kDmap_TitleColor);
  Dmap_DrawTotals(&cv, width - side, kDmap_TitleY);
  // Code 5 is the d-pad, 4 the Y button, 3 the X button, 2 the B button, 1 the A button.
  // A pins only when zoomed in, where the cross shows the place.
  char hint[128];
  if (g_dmap_note >= 0)
    snprintf(hint, sizeof(hint), "\5 Move   \1 Type   \4 Aa   \2 Erase   Start Done");
  else if (g_dmap_list)
    snprintf(hint, sizeof(hint), "\5 Choose   \1 Select   \2 Back");
  else
    snprintf(hint, sizeof(hint), "\5 Move   L R Zoom   \4 Link   %sStart List   %s\2 Close",
             Dmap_BirdPointAtCross() >= 0 ? "\1 Fly here   " : g_dmap_step > 0 ? "\1 Pin   " : "",
             !Dmap_CanSwitchWorld() ? "" : Hud_XHoldsItem() ? "\3 World   " : "Select World   ");
  Dmap_DrawHint(&cv, hint);
}

// For tests: the whole world at one pixel per world pixel (4096 x 4096).
void DetailedMap_RenderWorld(int world, uint8 *pixels, int pitch) {
  Dmap_BuildWorld(world);
  DmapWorld *w = &g_dmap[world];
  for (int y = 0; y < kDmap_World; y++) {
    uint32 *dst = (uint32 *)(pixels + (size_t)y * pitch);
    for (int x = 0; x < kDmap_World; x++)
      dst[x] = w->pal[(y >> 9) * 8 + (x >> 9)][w->index[y * kDmap_World + x]];
  }
}
