// Seamless overworld (SW-4 to SW-8 in docs/modern-tracker.md).
//
// The game keeps the map16 cells (16x16 pixels) of the current overworld area in a 64x64 buffer
// at RAM 0x2000 (dung_bg2) and finds a cell with ((y - base) & mask, (x - base) & mask). Past
// the area edge that wraps to the other side of the area. With this feature the buffer holds a
// window of 64x64 cells around the camera instead, filled from every area that the window
// touches, and the mask is 1024 pixels for small areas too. So the game's own tile reads and
// writes (collision, bushes, bombs) work across an area edge, and the PPU draws BG2 from the
// window: neighbor areas show with their own tiles and colors.
//
// Each area that the window touches has a store: its map16 cells, its BG tiles and its BG
// colors. A store is made by running the game's own loaders on RAM and then putting RAM back.
// Cells move between the window and the stores when the window moves. The stores are not game
// state: after a snapshot load they are made again from the game data.
//
// When Link walks into another area across an open edge, the game switches to that area at
// once (the handoff): no scroll and no fade.
//
// Sprites live across open edges. A sprite's area is sprite_room: the area whose sprite list
// spawned it. The game spawns the sprites of open neighbor areas as their spawn points come
// near the screen, keeps every sprite at the handoff, and lets sprites walk on the tiles of
// open neighbors. The PPU draws each sprite with its own area's sprite tiles and colors.
//
// Followers keep following at the handoff, as over the edge scroll. The kiki and the locksmith
// stop following, as at the end of the edge scroll.

#include <string.h>
#include "seamless.h"
#include "assets.h"
#include "features.h"
#include "load_gfx.h"
#include "overworld.h"
#include "sprite.h"
#include "tagalong.h"
#include "variables.h"
#include "zelda_rtl.h"
#include "snes/ppu.h"

enum {
  kSeamStores = 12,
  kSeamWorldCells = 256,  // the world is 4096 pixels wide and high
  kSeamChrFirst = 0x2c00,  // the area's own BG tiles in VRAM (words)
  kSeamAnimChr = 0x3c00,   // then its animated tiles: Death Mountain has its own (Z-13)
  kSeamChrEnd = 0x3e00,
  kSeamAnimFrames = 3,
  kSeamAnimRam = 0xa680,   // the animated tiles' frames in RAM, 0x400 bytes each
  kSeamObjChrFirst = 0x5000,  // the area's own sprite tiles in VRAM (words)
  kSeamObjChrEnd = 0x6000,
  // The window holds these pixels before and after the camera, on both axes. The game's
  // tilemap loads read 8 cells before and 24 cells after the cell at the camera, and the
  // widescreen sides and the sprites near the screen need less.
  kSeamZoneBefore = 160,
  kSeamZoneAfter = 432,
};

typedef struct SeamStore {
  bool used, has_gfx;
  uint8 area;
  uint32 last_use;
  uint16 map16[64 * 64];  // the area's cells, laid out as the game loads them
  uint16 chr[kSeamChrEnd - kSeamChrFirst];
  uint16 anim[kSeamAnimFrames][kSeamChrEnd - kSeamAnimChr];  // the frames of the animated tiles
  uint8 anim_sheet;
  uint16 obj_chr[kSeamObjChrEnd - kSeamObjChrFirst];
  uint16 obj_cgram[128];  // CGRAM 128-255 of the area; only the Sp5L and Sp6L colors differ
  uint16 bg_cgram[128];   // CGRAM 0-127 of the area; gfx.cgram has them as this frame shows them
  PpuSeamSource gfx;
} SeamStore;

static SeamStore g_seam_stores[kSeamStores];
static uint32 g_seam_clock;
static bool g_seam_in_sandbox, g_seam_keep_stores;
static uint8 g_seam_ram_copy[0x20000];
// Drawing only: the area of the sprite that wrote each OAM entry this frame (0xff for none).
static uint8 g_seam_oam_owner[128];
static uint8 g_seam_oam_before[0x200];
static bool g_seam_oam_saved;
static int g_seam_running_sprite = -1;
// Zoom out: the stores hold every area of an edge scroll (Seam_DrawsFromStores).
static bool g_seam_scroll_stores;

static bool Seam_FeatureOn(void) {
  return (enhanced_features1 & kFeatures1_SeamlessOverworld) != 0;
}

void Seamless_SetSandbox(bool on) {
  g_seam_in_sandbox = on;
}

bool Seamless_Active(void) {
  return Seam_FeatureOn() && main_module_index == 9 && BYTE(overworld_screen_index) < 0x80;
}

// Area geometry, in cells.
static int Seam_AreaX0(int area) { return kOverworld_OffsetBaseX[area & 0x3f] >> 4; }
static int Seam_AreaY0(int area) { return kOverworld_OffsetBaseY[area & 0x3f] >> 4; }
static int Seam_AreaSize(int area) { return kOverworldMapIsSmall[area & 0x3f] ? 32 : 64; }

static bool Seam_IsDeathMountain(int area) {
  int a = area & 0xbf;
  return a == 3 || a == 5 || a == 7;
}

// The sheet of an area's animated tiles (water), as the game picks it.
static int Seam_AnimSheet(int area) {
  return Seam_IsDeathMountain(area) ? 0x58 : 0x5a;
}

// Do the two areas meet at an edge or a corner (or are they the same)?
static bool Seam_AreasTouch(int a, int b) {
  int ax = Seam_AreaX0(a), ay = Seam_AreaY0(a), an = Seam_AreaSize(a);
  int bx = Seam_AreaX0(b), by = Seam_AreaY0(b), bn = Seam_AreaSize(b);
  return ax <= bx + bn && bx <= ax + an && ay <= by + bn && by <= ay + an;
}

// The area of the current world that owns world cell (cx, cy), or -1 outside the world.
static int Seam_AreaAt(int cx, int cy) {
  if ((unsigned)cx >= kSeamWorldCells || (unsigned)cy >= kSeamWorldCells)
    return -1;
  return Overworld_GetAreaHead((cy >> 5) * 8 + (cx >> 5)) | (BYTE(overworld_screen_index) & 0x40);
}

// The BG1 overlay of an area, as Overworld_LoadOverlays2 picks it.
static int Seam_Overlay(int area) {
  if (area == 3 || area == 5 || area == 7)
    return 0x95;
  if (area == 0x43 || area == 0x45 || area == 0x47)
    return 0x9c;
  if (area == 0x70)
    return (save_ow_event_info[0x70] & 0x20) ? 0x9c : 0x9f;
  return sram_progress_indicator < 2 ? 0x9f : 0x96;
}

// Can Link walk between these two areas without an edge transition? Not when one of them has
// a forest canopy (0x00, 0x40) or the pyramid's second BG layer (0x5b), or when the overlay
// changes. The castle (0x1b) runs the same BG1 scroll code, but it has no second layer to show.
static bool Seam_PairOk(int a, int b) {
  if (b < 0 || a >= 0x80 || b >= 0x80 || (a & 0x40) != (b & 0x40))
    return false;
  int sa = a & 0x3f, sb = b & 0x3f;
  if (sa == 0 || sb == 0 || a == 0x5b || b == 0x5b)
    return false;
  return Seam_Overlay(a) == Seam_Overlay(b);
}

// Every neighbor along one side of the current area must allow the walk.
static bool Seam_SideOpen(int side) {
  int a = BYTE(overworld_screen_index);
  int x0 = Seam_AreaX0(a) >> 5, y0 = Seam_AreaY0(a) >> 5, n = Seam_AreaSize(a) >> 5;
  for (int k = 0; k < n; k++) {
    int sx = side == 2 ? x0 - 1 : side == 3 ? x0 + n : x0 + k;
    int sy = side == 0 ? y0 - 1 : side == 1 ? y0 + n : y0 + k;
    if ((unsigned)sx >= 8 || (unsigned)sy >= 8)
      return false;
    if (!Seam_PairOk(a, Overworld_GetAreaHead(sy * 8 + sx) | (a & 0x40)))
      return false;
  }
  return true;
}

// The window holds the current area: no transition changed the area since it was set up.
static bool Seam_WindowOk(void) {
  int a = BYTE(overworld_screen_index);
  return (seam_state & 1) && seam_base_cx == Seam_AreaX0(a) && seam_base_cy == Seam_AreaY0(a);
}

bool Seamless_HasWindow(void) {
  return Seamless_Active() && Seam_WindowOk();
}

bool Seamless_EdgeOpen(int side) {
  return Seamless_Active() && Seam_WindowOk() && submodule_index == 0 && !(seam_state & 2) &&
         Seam_SideOpen(side);
}

int Seamless_WorldEdgeMargin(int side) {
  if (!Zoom_Active())
    return 0;
  int a = BYTE(overworld_screen_index);
  int x0 = Seam_AreaX0(a), y0 = Seam_AreaY0(a), n = Seam_AreaSize(a);
  bool edge = side == 0 ? y0 == 0 : side == 1 ? y0 + n == kSeamWorldCells :
              side == 2 ? x0 == 0 : x0 + n == kSeamWorldCells;
  return !edge ? 0 : side < 2 ? g_zoom.top : g_zoom.side;
}

bool Seamless_CameraReturns(void) {
  return Seamless_Active() && (seam_state & 2) != 0;
}

void Seamless_CameraPanned(void) {
  seam_state |= 4;  // Seam_FixNativeTilemap draws the tilemap again
}

// The camera is where the original game can have it in this area.
static bool Seam_CameraInArea(void) {
  int x = BG2HOFS_copy2, y = BG2VOFS_copy2, m = ow_cam_margin;
  return x >= ow_scroll_vars0.xstart + m && x <= ow_scroll_vars0.xend - m &&
         y >= ow_scroll_vars0.ystart && y <= ow_scroll_vars0.yend;
}

static void Seam_FixNativeTilemap(void);

bool Seamless_AllowEdgeTransition(int dir) {
  if (!Seamless_Active() || !Seam_WindowOk())
    return true;
  if (Seam_SideOpen(dir == 8 ? 0 : dir == 4 ? 1 : dir == 2 ? 2 : 3))
    return false;  // Link walks on, and the handoff switches the area
  if (Seam_CameraInArea()) {
    Seam_FixNativeTilemap();
    return true;
  }
  // The edge scroll starts from a camera inside the area. Keep Link at the edge while the
  // camera moves back (OwCam_PanIntoRange).
  seam_state |= 2;
  link_x_coord = link_x_coord_prev;
  link_y_coord = link_y_coord_prev;
  return false;
}

// ---- Stores

static SeamStore *Seam_FindStore(int area) {
  for (int i = 0; i < kSeamStores; i++) {
    SeamStore *st = &g_seam_stores[i];
    if (st->used && st->area == area) {
      st->last_use = ++g_seam_clock;
      return st;
    }
  }
  return NULL;
}

static SeamStore *Seam_NewStore(int area) {
  SeamStore *best = &g_seam_stores[0];
  for (int i = 0; i < kSeamStores; i++) {
    SeamStore *st = &g_seam_stores[i];
    if (!st->used) {
      best = st;
      break;
    }
    if (st->last_use < best->last_use)
      best = st;
  }
  best->used = true;
  best->has_gfx = false;
  best->area = area;
  best->last_use = ++g_seam_clock;
  best->gfx.chr = best->chr;
  best->gfx.objChr = best->obj_chr;
  return best;
}

static void Seam_DropStores(void) {
  for (int i = 0; i < kSeamStores; i++)
    g_seam_stores[i].used = false;
  g_seam_scroll_stores = false;
}

// Run the game's own loaders for an area on RAM, keep what they made, and put RAM back.
static void Seam_BuildStore(SeamStore *st, bool map16) {
  memcpy(g_seam_ram_copy, g_ram, sizeof(g_seam_ram_copy));
  g_seam_in_sandbox = true;
  int area = st->area;
  BYTE(overworld_screen_index) = area;
  BYTE(overworld_area_index) = area;
  Overworld_LoadGFXAndScreenSize();
  if (map16) {
    Overworld_DecompressAndDrawAllQuadrants();
    Overworld_HandleOverlaysAndBombDoors();
    memcpy(st->map16, dung_bg2, sizeof(st->map16));
  }
  LoadTransAuxGFX();
  PrepTransAuxGfx();
  memcpy(st->chr, &g_ram[0x10000], sizeof(st->chr));
  st->anim_sheet = Seam_AnimSheet(area);
  DecompressAnimatedOverworldTiles(st->anim_sheet);
  memcpy(st->anim, &g_ram[kSeamAnimRam], sizeof(st->anim));
  LoadNewSpriteGFXSet();
  memcpy(st->obj_chr, &g_ram[0x10000], sizeof(st->obj_chr));
  // The main colors first, as a map load does: Death Mountain has its own (Z-13).
  OverworldLoadScreensPaletteSet();
  Overworld_LoadPalettes(kOverworldBgPalettes[area], overworld_sprite_palettes[area]);
  Overworld_CopyPalettesToCache();
  if (sram_progress_indicator >= 2)
    Overworld_SetFixedColAndScroll();
  memcpy(st->bg_cgram, main_palette_buffer, sizeof(st->bg_cgram));
  memcpy(st->gfx.cgram, st->bg_cgram, sizeof(st->gfx.cgram));
  memcpy(st->obj_cgram, main_palette_buffer + 128, sizeof(st->obj_cgram));
  st->has_gfx = true;
  memcpy(g_ram, g_seam_ram_copy, sizeof(g_seam_ram_copy));
  g_seam_in_sandbox = false;
}

static SeamStore *Seam_GetStore(int area, bool need_gfx) {
  SeamStore *st = Seam_FindStore(area);
  if (st == NULL) {
    st = Seam_NewStore(area);
    Seam_BuildStore(st, true);
  } else if (need_gfx && !st->has_gfx) {
    Seam_BuildStore(st, false);
  }
  return st;
}

// Keep the graphics on screen in the current area's store, before the area changes.
static void Seam_CaptureGfx(SeamStore *st) {
  memcpy(st->chr, &g_zenv.vram[kSeamChrFirst], sizeof(st->chr));
  memcpy(st->anim, &g_ram[kSeamAnimRam], sizeof(st->anim));
  st->anim_sheet = Seam_AnimSheet(st->area);
  memcpy(st->obj_chr, &g_zenv.vram[kSeamObjChrFirst], sizeof(st->obj_chr));
  memcpy(st->bg_cgram, main_palette_buffer, sizeof(st->bg_cgram));
  memcpy(st->gfx.cgram, st->bg_cgram, sizeof(st->gfx.cgram));
  memcpy(st->obj_cgram, main_palette_buffer + 128, sizeof(st->obj_cgram));
  st->has_gfx = true;
}

// ---- The window

static int Seam_Slot(int cx, int cy) {
  return ((cy - seam_base_cy) & 63) * 64 + ((cx - seam_base_cx) & 63);
}

static bool Seam_InWindow(int cx, int cy) {
  return (unsigned)(cx - seam_win_cx) < 64 && (unsigned)(cy - seam_win_cy) < 64;
}

// The cell that a buffer column (or row) holds: the one inside the window.
static int Seam_Held(int i, int base, int win) {
  return win + ((i + base - win) & 63);
}

// Copy one cell between the window and the store of its area.
static void Seam_SyncCell(int cx, int cy, bool to_store) {
  int area = Seam_AreaAt(cx, cy);
  if (area < 0)
    return;
  SeamStore *st = Seam_GetStore(area, false);
  uint16 *s = &st->map16[(cy - Seam_AreaY0(area)) * 64 + (cx - Seam_AreaX0(area))];
  uint16 *w = &dung_bg2[Seam_Slot(cx, cy)];
  if (to_store)
    *s = *w;
  else
    *w = *s;
}

static void Seam_FlushWindow(void) {
  for (int j = 0; j < 64; j++) {
    int cy = Seam_Held(j, seam_base_cy, seam_win_cy);
    for (int i = 0; i < 64; i++)
      Seam_SyncCell(Seam_Held(i, seam_base_cx, seam_win_cx), cy, true);
  }
}

// Fill the whole window from the stores.
static void Seam_FillWindow(void) {
  for (int j = 0; j < 64; j++) {
    int cy = Seam_Held(j, seam_base_cy, seam_win_cy);
    for (int i = 0; i < 64; i++)
      Seam_SyncCell(Seam_Held(i, seam_base_cx, seam_win_cx), cy, false);
  }
}

static void Seam_MoveWindow(int win_cx, int win_cy) {
  if (win_cx == seam_win_cx && win_cy == seam_win_cy)
    return;
  for (int j = 0; j < 64; j++) {
    int oy = Seam_Held(j, seam_base_cy, seam_win_cy), ny = Seam_Held(j, seam_base_cy, win_cy);
    for (int i = 0; i < 64; i++) {
      int ox = Seam_Held(i, seam_base_cx, seam_win_cx), nx = Seam_Held(i, seam_base_cx, win_cx);
      if (ox != nx || oy != ny) {
        Seam_SyncCell(ox, oy, true);
        Seam_SyncCell(nx, ny, false);
      }
    }
  }
  seam_win_cx = win_cx;
  seam_win_cy = win_cy;
}

// Move a window edge so that cells [z0, z1) fit, and keep the window in the world.
static int Seam_Fit(int win, int z0, int z1) {
  if (z0 < win)
    win = z0;
  if (z1 > win + 64)
    win = z1 - 64;
  return win < 0 ? 0 : win > kSeamWorldCells - 64 ? kSeamWorldCells - 64 : win;
}

static void Seam_FollowCamera(void) {
  int x = BG2HOFS_copy2, y = BG2VOFS_copy2;
  // A zoomed view reaches further from the camera.
  int zx = Zoom_Active() ? g_zoom.side + 32 : 0, zy = Zoom_Active() ? g_zoom.top + 32 : 0;
  int bx = IntMax(kSeamZoneBefore, zx), ax = IntMax(kSeamZoneAfter, 256 + zx);
  int by = IntMax(kSeamZoneBefore, zy), ay = IntMax(kSeamZoneAfter, 224 + zy);
  Seam_MoveWindow(Seam_Fit(seam_win_cx, (x - bx) >> 4, (x + ax + 15) >> 4),
                  Seam_Fit(seam_win_cy, (y - by) >> 4, (y + ay + 15) >> 4));
}

static void Seam_SetMask(void) {
  overworld_offset_mask_y = 0x3f0;
  overworld_offset_mask_x = 0x3f0 >> 3;
}

// The camera is where the original game can have it in this area, without the widescreen
// margin.
static bool Seam_CameraInNativeRange(void) {
  int x = BG2HOFS_copy2, y = BG2VOFS_copy2;
  return x >= ow_scroll_vars0.xstart && x <= ow_scroll_vars0.xend &&
         y >= ow_scroll_vars0.ystart && y <= ow_scroll_vars0.yend;
}

static void Seam_LoadNeighborSpritesNearCamera(void);
static void Seam_CullNeighborSprites(void);

// The game loaded the current area into the buffer: keep it in a store, fill the rest of the
// window from the neighbors, and switch to the window layout.
static void Seam_Init(void) {
  int area = BYTE(overworld_screen_index);
  SeamStore *st = Seam_FindStore(area);
  if (st == NULL)
    st = Seam_NewStore(area);
  memcpy(st->map16, dung_bg2, sizeof(st->map16));
  st->has_gfx = false;
  seam_base_cx = Seam_AreaX0(area);
  seam_base_cy = Seam_AreaY0(area);
  seam_win_cx = Seam_Fit(seam_base_cx, seam_base_cx, seam_base_cx);
  seam_win_cy = Seam_Fit(seam_base_cy, seam_base_cy, seam_base_cy);
  int x0 = seam_base_cx, y0 = seam_base_cy, n = Seam_AreaSize(area);
  for (int j = 0; j < 64; j++) {
    int cy = Seam_Held(j, seam_base_cy, seam_win_cy);
    for (int i = 0; i < 64; i++) {
      int cx = Seam_Held(i, seam_base_cx, seam_win_cx);
      if ((unsigned)(cx - x0) >= (unsigned)n || (unsigned)(cy - y0) >= (unsigned)n)
        Seam_SyncCell(cx, cy, false);
    }
  }
  seam_state = 1;
  g_seam_scroll_stores = false;
  // A map load with the camera outside the area (a mirror warp next to an open edge) leaves
  // the tilemap pointers away from the camera.
  if (!Seam_CameraInNativeRange())
    seam_state |= 4;
  Seam_SetMask();
  // The game spawned the area's sprites near the camera. Do the same for the neighbors.
  Seam_LoadNeighborSpritesNearCamera();
}

static void Seam_FinishMusic(void) {
  uint8 m = overworld_music[BYTE(overworld_screen_index)];
  sound_effect_ambient = m >> 4;
  if (music_unk1 == 0xf1)
    music_control = m & 0xf;
}

void Seamless_Update(void) {
  if (!Seamless_Active())
    return;
  if (!(seam_state & 1)) {
    // Set up the window once the game has loaded the area and runs it, or walks Link out of
    // a door (submodules 9 to 11).
    if (submodule_index != 0 && (submodule_index < 9 || submodule_index > 11))
      return;
    Seam_Init();
  }
  if (!Seam_WindowOk())
    return;  // an edge transition is under way
  if (seam_music_timer && --seam_music_timer == 0)
    Seam_FinishMusic();
  Seam_FollowCamera();
  Seam_FixNativeTilemap();
  Seam_CullNeighborSprites();
  // Sprites start where the edge of the view passes. When the view grows (the live zoom), or a
  // save loads at the start, that misses what is inside it already.
  static int range;
  int now = Zoom_Active() ? Screen_RangeX() : 0;
  if (now != range && submodule_index == 0) {
    if (now > range)
      Sprite_ActivateAllProxima();
    range = now;
  }
}

void Seamless_BeforeMapLoad(void) {
  if (g_seam_in_sandbox || !Seam_FeatureOn())
    return;
  seam_state = 0;
  seam_sprite_pending = 0;
  // An edge transition keeps the stores: the old area still shows during the scroll. The new
  // area's store is made again from the buffer.
  if (!g_seam_keep_stores)
    Seam_DropStores();
  g_seam_keep_stores = false;
}

void Seamless_BeforeAreaChange(void) {
  if (!Seamless_Active() || !Seam_WindowOk())
    return;
  Seam_FlushWindow();
  Seam_CaptureGfx(Seam_GetStore(BYTE(overworld_screen_index), false));
  g_seam_keep_stores = true;
  g_seam_scroll_stores = true;
  seam_music_timer = 0;
  seam_state &= ~2;
}

bool Seamless_TilemapHasCell(uint16 pos) {
  if (!Seamless_Active() || !Seam_WindowOk())
    return true;
  int cx = Seam_Held((pos >> 1) & 63, seam_base_cx, seam_win_cx);
  int cy = Seam_Held((pos >> 7) & 63, seam_base_cy, seam_win_cy);
  return Seam_AreaAt(cx, cy) == BYTE(overworld_screen_index);
}

// ---- Sprites

// Is this area the current one, or a neighbor that the game draws and plays next to it?
static bool Seam_AreaIsOpen(int area) {
  int cur = BYTE(overworld_screen_index);
  return area == cur || (Seam_PairOk(cur, area) && Seam_AreasTouch(cur, area));
}

bool Seamless_SpriteIsForeign(int k) {
  return Seamless_Active() && sprite_room[k] != BYTE(overworld_area_index);
}

bool Seamless_SpriteTileOpen(uint16 x, uint16 y) {
  if (!Seamless_Active() || !Seam_WindowOk())
    return false;
  int cx = x >> 4, cy = y >> 4, area = Seam_AreaAt(cx, cy);
  return area >= 0 && Seam_InWindow(cx, cy) && Seam_AreaIsOpen(area);
}

// The spawn point number (sprite_N_word) of cell (rx, ry) of an area, as Overworld_LoadSprites
// makes it.
static uint16 Seam_SpawnBlk(int rx, int ry) {
  return ((ry >> 4) * 4 + (rx >> 4)) << 8 | (ry & 15) << 4 | (rx & 15);
}

// The sprite type that the area's sprite list spawns at cell (rx, ry) of the area, or -1 for
// none or an overlord. A later entry for the same cell wins, as in Overworld_LoadSprites.
static int Seam_SpawnTypeAt(int area, int rx, int ry) {
  int type = -1;
  for (const uint8 *p = GetOverworldSpritePtr(area); p[0] != 0xff; p += 3) {
    if (p[0] == ry && p[1] == rx && p[2] != 0xf4)
      type = p[2];
  }
  return type < 0xf3 ? type : -1;
}

void Seamless_LoadNeighborSprite(uint16 x, uint16 y) {
  if (!Seamless_Active() || !Seam_WindowOk())
    return;
  int cx = x >> 4, cy = y >> 4, area = Seam_AreaAt(cx, cy);
  if (area < 0 || area == BYTE(overworld_screen_index) || !Seam_AreaIsOpen(area) ||
      !Seam_InWindow(cx, cy))
    return;
  int rx = cx - Seam_AreaX0(area), ry = cy - Seam_AreaY0(area);
  int type = Seam_SpawnTypeAt(area, rx, ry);
  if (type < 0)
    return;
  // The game keeps a bit per spawn point of the current area. For a neighbor the sprite
  // itself tells that its spawn point is in use.
  uint16 blk = Seam_SpawnBlk(rx, ry);
  for (int k = 15; k >= 0; k--) {
    if (sprite_state[k] != 0 && sprite_room[k] == area && sprite_N_word[k] == blk)
      return;
  }
  int k = Overworld_AllocSprite(type + 1);
  if (k < 0)
    return;
  // As Overworld_LoadProximaSpriteIfAlive, in the neighbor's coordinates.
  sprite_N_word[k] = blk;
  sprite_type[k] = type;
  sprite_state[k] = 8;
  sprite_x_lo[k] = cx << 4, sprite_x_hi[k] = cx >> 4;
  sprite_y_lo[k] = cy << 4, sprite_y_hi[k] = cy >> 4;
  sprite_floor[k] = 0;
  sprite_subtype[k] = 0;
  sprite_die_action[k] = 0;
  sprite_room[k] = area;
  seam_sprite_pending |= 1 << k;  // its setup sets sprite_room to the current area
}

void Seamless_OnSpritePrep(int k, uint8 old_room) {
  if (!Seamless_Active())
    return;
  if (seam_sprite_pending & (1 << k)) {
    // A neighbor spawned it: it belongs to the area at its spawn point. The bit stays until
    // the setup is over, because some setups load the properties of a second type.
    int area = Seam_AreaAt((sprite_x_lo[k] | sprite_x_hi[k] << 8) >> 4,
                           (sprite_y_lo[k] | sprite_y_hi[k] << 8) >> 4);
    if (area >= 0)
      sprite_room[k] = area;
  } else if (sprite_state[k] == 9 && old_room != sprite_room[k] && Seam_AreaIsOpen(old_room)) {
    // A sprite of a neighbor changes its type: it stays with its area.
    sprite_room[k] = old_room;
  }
}

void Seamless_OnSpriteSpawned(int k, int j) {
  if (!Seamless_Active())
    return;
  // A sprite of a neighbor spawns sprites of its own area (arrows, rocks). An overlord's
  // sprites and the current area's belong to the current area.
  seam_sprite_pending &= ~(1 << j);
  bool from_neighbor = k == g_seam_running_sprite && Seamless_SpriteIsForeign(k);
  sprite_room[j] = from_neighbor ? sprite_room[k] : BYTE(overworld_area_index);
}

void Seamless_BeforeSprite(int k) {
  g_seam_running_sprite = k;
  g_seam_oam_saved = sprite_state[k] != 0 && Seamless_SpriteIsForeign(k);
  if (g_seam_oam_saved)
    memcpy(g_seam_oam_before, &g_ram[0x800], sizeof(g_seam_oam_before));
}

void Seamless_AfterSprite(int k) {
  g_seam_running_sprite = -1;
  if ((seam_sprite_pending & (1 << k)) && sprite_state[k] != 8)
    seam_sprite_pending &= ~(1 << k);  // the setup is over
  if (!g_seam_oam_saved || !Seamless_SpriteIsForeign(k))
    return;
  // The OAM entries that the sprite's code changed are its own.
  const uint32 *now = (const uint32 *)&g_ram[0x800], *before = (const uint32 *)g_seam_oam_before;
  for (int i = 0; i < 128; i++) {
    if (now[i] != before[i])
      g_seam_oam_owner[i] = sprite_room[k];
  }
}

void Seamless_OnOamCleared(void) {
  memset(g_seam_oam_owner, 0xff, sizeof(g_seam_oam_owner));
}

// The cells that Sprite_ActivateAllProxima probes around the camera.
static void Seam_ProximaRect(int *cx0, int *cy0, int *ncx, int *ncy) {
  int xt = Screen_RangeX(), yt = Screen_RangeY();
  *cx0 = (BG2HOFS_copy2 - 2 * xt - 0x10) >> 4;
  *cy0 = (BG2VOFS_copy2 - 0x30 - yt) >> 4;
  *ncx = Zoom_Active() ? 18 + xt * 3 / 16 : 22 + (xt >> 3);
  *ncy = 22 + (yt >> 3);
}

static void Seam_RemoveSprite(int k) {
  sprite_state[k] = 0;
  seam_sprite_pending &= ~(1 << k);
}

// The game kills a sprite that leaves the screen, but some sprites (drops, apples) wait there
// instead, until the next edge scroll clears the old area. A sprite of another area must not
// wait: there may be no edge scroll for a long time. Its spawn point brings it back.
static void Seam_CullNeighborSprites(void) {
  int xt = Screen_RangeX(), yt = Screen_RangeY();
  for (int k = 15; k >= 0; k--) {
    uint8 st = sprite_state[k];
    if (st == 0 || st == 10 || sprite_type[k] == 0x6c || !Seamless_SpriteIsForeign(k))
      continue;
    // The bounds of Sprite_PrepOamCoordOrDoubleRet.
    uint16 x = (sprite_x_lo[k] | sprite_x_hi[k] << 8) - BG2HOFS_copy2;
    uint16 y = (sprite_y_lo[k] | sprite_y_hi[k] << 8) - BG2VOFS_copy2;
    if ((uint16)(x + 0x40 + xt) >= 0x170 + xt * 2 || (uint16)(y + 0x40 + yt) >= 0x170 + yt * 2)
      Seam_RemoveSprite(k);
  }
}

static void Seam_LoadNeighborSpritesNearCamera(void) {
  int cx0, cy0, ncx, ncy;
  Seam_ProximaRect(&cx0, &cy0, &ncx, &ncy);
  for (int j = 0; j < ncy; j++) {
    for (int i = 0; i < ncx; i++) {
      if (cx0 + i >= 0 && cy0 + j >= 0)
        Seamless_LoadNeighborSprite((cx0 + i) * 16, (cy0 + j) * 16);
    }
  }
}

// ---- The handoff

// Make the BG2 tilemap in VRAM and its load pointers match the camera, the way the game sets
// them when Link leaves a dungeon. The game then keeps the tilemap up to date while the camera
// moves, so it is right when the PPU draws from it again (during an edge transition).
static void Seam_RedrawNative(SeamStore *st) {
  int area = st->area;
  // The pointer follows the cell at the top left of the camera.
  int col = (BG2HOFS_copy2 - Seam_AreaX0(area) * 16 + 8) >> 4;
  int row = (BG2VOFS_copy2 - Seam_AreaY0(area) * 16 + 8) >> 4;
  // The pointers stop at these limits (CheckForNewlyLoadedMapAreas_*).
  col = col < 0 ? 0 : col > 0x30 ? 0x30 : col;
  row = row < 0 ? 0 : row > 0x30 ? 0x30 : row;
  uint16 src_off = row * 0x80 + col * 2;
  // A small area fits the tilemap: draw all of it, as Overworld_LoadAmbientOverlay does.
  map16_load_src_off = kOverworldMapIsSmall[area & 0x3f] ? 0x390 : src_off;
  for (int i = 0; i < 2; i++) {
    map16_load_var2 = (map16_load_src_off - 0x400 & 0xf80) >> 7;
    map16_load_dst_off = (map16_load_src_off - 0x10 & 0x3e) >> 1;
    if (i == 0) {
      Map16ToMap8((const uint8 *)st->map16, 0);
      for (int j = 0; j < 64; j++)
        memcpy(&g_zenv.vram[(&word_7F4000)[j]], &dung_bg2_attr_table[j * 0x80], 0x80);
      map16_load_src_off = src_off;
    }
  }
  overworld_unk1 = overworld_unk1_neg = 0;
  overworld_unk3 = overworld_unk3_neg = 0;
  BYTE(overworld_screen_trans_dir_bits2) = 0;
}

// The camera can be outside the area's camera range: after a handoff, or past an open side.
// The game never has it there. Its load pointers stop at the range, and when the camera comes
// back they lag behind it, so its row and column loads write over cells on the screen. While
// the camera is outside, draw the tilemap again each frame with the pointers of the nearest
// camera in the range, and once more when the camera is back inside. A load of the game in
// that frame then goes to cells off the screen.
static void Seam_FixNativeTilemap(void) {
  if (Seam_CameraInNativeRange()) {
    if (!(seam_state & 4))
      return;
    seam_state &= ~4;
  } else {
    seam_state |= 4;
  }
  Seam_FlushWindow();
  Seam_RedrawNative(Seam_GetStore(BYTE(overworld_screen_index), false));
}

// The old area's sprites live on as sprites of a neighbor. The new area's sprite list replaces
// the old one, as after an edge scroll. Its sprites near the camera came already while it was
// a neighbor, so only its overlords start here.
static void Seam_SwapSprites(void) {
  uint8 area = BYTE(overworld_area_index);
  // As Sprite_InitializeSlots after an edge scroll, but only for areas that are not open now.
  // Some sprites never die off screen, so this keeps the slots free.
  for (int k = 15; k >= 0; k--) {
    uint8 st = sprite_state[k];
    if (st != 0 && st != 10 && sprite_type[k] != 0x6c && !Seam_AreaIsOpen(sprite_room[k]))
      Seam_RemoveSprite(k);
  }
  for (int k = 7; k >= 0; k--) {
    if (overlord_type[k] && overlord_spawned_in_area[k] != area)
      overlord_type[k] = 0;
  }
  Sprite_ResetAll_noDisable();
  Overworld_LoadSprites();
  // The spawn points of the new area's live sprites are in use.
  for (int k = 15; k >= 0; k--) {
    uint16 blk = sprite_N_word[k];
    if (sprite_state[k] != 0 && sprite_room[k] == area && blk < 0x1000)
      overworld_sprite_was_loaded[blk >> 3] |= 0x80 >> (blk & 7);
  }
  int cx0, cy0, ncx, ncy;
  Seam_ProximaRect(&cx0, &cy0, &ncx, &ncy);
  int x0 = Seam_AreaX0(area), y0 = Seam_AreaY0(area);
  for (const uint8 *p = GetOverworldSpritePtr(area); p[0] != 0xff; p += 3) {
    if (p[2] >= 0xf3 && p[2] != 0xf4 && (unsigned)(x0 + p[1] - cx0) < (unsigned)ncx &&
        (unsigned)(y0 + p[0] - cy0) < (unsigned)ncy)
      Overworld_LoadProximaSpriteIfAlive(Seam_SpawnBlk(p[1], p[0]));
  }
}

static void Seam_SwitchArea(int area) {
  int old = BYTE(overworld_screen_index);
  // The old area keeps its cells and its graphics in its store.
  Seam_FlushWindow();
  Seam_CaptureGfx(Seam_GetStore(old, false));

  // The area change of OverworldHandleTransitions and of the edge scroll, all at once.
  Follower_Disable();
  if (old == 0x2a)
    sound_effect_ambient = 0x80;
  BYTE(overworld_screen_index) = area;
  BYTE(overworld_area_index) = area;
  if (!savegame_is_darkworld || link_item_moon_pearl) {
    uint8 music = overworld_music[area];
    if ((music & 0xf0) == 0)
      sound_effect_ambient = 5;
    if (!ZeldaIsPlayingMusicTrack(music & 0xf))
      music_control = 0xf1;
  }
  seam_music_timer = 40;
  Overworld_LoadGFXAndScreenSize();
  save_ow_event_info[0x3b] &= ~0x20;
  save_ow_event_info[0x7b] &= ~0x20;
  save_dung_info[267] &= ~0x80;
  save_dung_info[40] &= ~0x100;
  if ((area & 0x3f) == 0x3b) {
    // Its overlay flag was just cleared: make the store again.
    SeamStore *st = Seam_FindStore(area);
    if (st)
      st->used = false;
  }
  Overworld_LoadPalettes(kOverworldBgPalettes[area], overworld_sprite_palettes[area]);
  Overworld_CopyPalettesToCache();

  // BG and sprite tiles go to VRAM now. The game uploads them over the scroll.
  LoadTransAuxGFX();
  PrepTransAuxGfx();
  memcpy(&g_zenv.vram[kSeamChrFirst], &g_ram[0x10000], 0x2000);
  LoadNewSpriteGFXSet();
  memcpy(&g_zenv.vram[0x5000], &g_ram[0x10000], 0x2000);
  incremental_counter_for_vram = 16;

  // The window stays where it is, laid out from the new area's corner.
  seam_base_cx = Seam_AreaX0(area);
  seam_base_cy = Seam_AreaY0(area);
  Seam_FillWindow();
  Seam_SetMask();

  word_7E04C8 = 0;
  num_memorized_tiles = 0;
  BYTE(ow_entrance_value) = 0;
  BYTE(big_rock_starting_address) = 0;
  Seam_SwapSprites();
  if (sram_progress_indicator >= 2)
    Overworld_SetFixedColAndScroll();
  Overworld_SetCameraBoundaries(overworld_area_is_big != 0, area & 0x3f);
  Seam_RedrawNative(Seam_GetStore(area, false));
  seam_state |= 4;
  Seam_FixNativeTilemap();
  flag_overworld_area_did_change = 1;
}

bool Seamless_Handoff(void) {
  seam_state &= ~2;
  if (!Seamless_Active() || !Seam_WindowOk() || submodule_index != 0)
    return false;
  // Link's area is the one with his position. The game uses the same point for
  // current_area_of_player, so the edge transition check sees the area's own edges.
  int cur = BYTE(overworld_screen_index);
  int x = link_x_coord, y = link_y_coord;
  int area = Seam_AreaAt(x >> 4, y >> 4);
  if (area == cur)
    return false;
  int x0 = Seam_AreaX0(cur) * 16, y0 = Seam_AreaY0(cur) * 16, n = Seam_AreaSize(cur) * 16;
  int side = y < y0 ? 0 : y >= y0 + n ? 1 : x < x0 ? 2 : 3;
  if (area < 0 || !Seam_SideOpen(side) || !Seam_PairOk(cur, area)) {
    // Past a corner into an area that is not open to this one: keep Link in the area.
    link_x_coord = link_x_coord_prev;
    link_y_coord = link_y_coord_prev;
    return true;
  }
  Seam_SwitchArea(area);
  return true;
}

// ---- Drawing

// Zoom out: the BG tilemap holds 512 pixels, too few for the zoomed view of an edge scroll. So
// the scroll draws every area from its store. Seamless_BeforeAreaChange filled the stores.
static bool Seam_DrawsFromStores(void) {
  return g_seam_scroll_stores && !Seam_WindowOk() && Zoom_Active();
}

bool Seamless_DrawsOverworld(void) {
  if (!Seam_FeatureOn() || player_is_indoors || BYTE(overworld_screen_index) >= 0x80 ||
      !(Seam_WindowOk() || Seam_DrawsFromStores()))
    return false;
  int mod = main_module_index;
  if (mod == 14)
    mod = saved_module_for_menu;
  // Zoom out also shows the overworld fade when Link falls into a hole (module 17), and the
  // world while Link dies and when a fairy brings him back (module 18; its red and black
  // screens between the two have BG1 and BG2 off).
  return mod == 9 || mod == 15 ||
         ((mod == 17 || (mod == 18 && (TM_copy & 3))) && (enhanced_features1 & kFeatures1_ZoomOut));
}

// Game over (module 18) fades the BG colors of the area to black as the iris closes, and back
// when a fairy revives Link: each channel one step per frame (the strict palette filters,
// PaletteFilter_RestoreBGSubstractiveStrict and PaletteFilter_RestoreBGAdditiveStrict). The
// colors of the other areas go the same way.
static void Seam_GameOverColors(uint16 *dst, const uint16 *src) {
  int down = 0, cap = 31;
  if (main_module_index == 18) {
    if (submodule_index == 3)
      down = BYTE(palette_filter_countdown);
    else if (submodule_index == 15)
      cap = BYTE(palette_filter_countdown);
    else if (submodule_index > 3)
      cap = 0;
  }
  memcpy(dst, src, 128 * sizeof(uint16));
  if (down == 0 && cap >= 31)
    return;
  // The filters change the backdrop (color 0) and the BG palettes 0x20-0x7f, not the HUD's.
  for (int i = 0; i < 128; i = i ? i + 1 : 0x20) {
    uint16 c = 0;
    for (int shift = 0; shift < 15; shift += 5)
      c |= IntMin(IntMax((src[i] >> shift & 0x1f) - down, 0), cap) << shift;
    dst[i] = c;
  }
}

// A flash whitens the BG colors of the area (Filter_Majorly_Whiten_Bg: the Ether medallion and
// HandleScreenFlash). This frame shows it when each BG color in CGRAM is the whitened one.
static bool Seam_BgFlashes(const Ppu *ppu) {
  bool changed = false;
  for (int i = 0x20; i < 128; i++) {
    uint16 c = Filter_Majorly_Whiten_Color(aux_palette_buffer[i]);
    if (ppu->cgram[i] != c)
      return false;
    changed |= c != aux_palette_buffer[i];
  }
  return changed;
}

void Seamless_AdjustSideSpace(int *extra_left, int *extra_right, int *extra_top, int *extra_bottom) {
  if (!Seamless_DrawsOverworld())
    return;
  int x = BG2HOFS_copy2, y = BG2VOFS_copy2, w = kSeamWorldCells * 16;
  *extra_left = x;
  *extra_right = w - 256 - x;
  *extra_top = y;
  *extra_bottom = w - 224 - y;
}

// The value that has the low 10 bits of a scroll register and is nearest to the game's copy.
static int Seam_NearScroll(int copy, int reg) {
  int d = (reg - copy) & 0x3ff;
  return copy + (d >= 0x200 ? d - 0x400 : d);
}

// The PPU sources of this frame: one per area other than the current one.
typedef struct SeamPpuSources {
  int n;
  SeamStore *store[kPpuSeamSources];
} SeamPpuSources;

// The source number (1 and up) of an area other than the current one, or 0 when all are taken.
static int Seam_PpuSource(SeamPpuSources *s, int area) {
  for (int k = 0; k < s->n; k++) {
    if (s->store[k]->area == area)
      return k + 1;
  }
  if (s->n == kPpuSeamSources)
    return 0;
  SeamStore *st = Seam_GetStore(area, true);
  g_zenv.ppu->seamSource[s->n] = &st->gfx;
  s->store[s->n] = st;
  return ++s->n;
}

void Seamless_ConfigurePpu(void) {
  Ppu *ppu = g_zenv.ppu;
  ppu->seamLayer = 0;
  ppu->seamSkySrc = 0;
  ppu->seamSkyHere = false;
  ppu->seamSkyKeep = 0;
  if (!Seam_FeatureOn())
    return;
  BgLayer *bg = &ppu->bgLayer[1];
  if (!Seamless_DrawsOverworld() || bg->tilemapAdr != 0 || bg->tileAdr != 0x2000)
    return;
  int sx = Seam_NearScroll(BG2HOFS_copy2, bg->hScroll);
  int sy = Seam_NearScroll(BG2VOFS_copy2, bg->vScroll);
  int tx0 = (sx - kPpuExtraLeftRight) >> 3, ty0 = (sy - ppu->extraTop) >> 3;
  int cur = BYTE(overworld_screen_index);
  bool from_stores = !Seam_WindowOk();
  SeamPpuSources sources = { 0 };
  const uint16 *map8 = GetMap16toMap8Table();
  for (int r = 0; r < kPpuSeamRows; r++) {
    int ty = ty0 + r, cy = ty >> 1;
    for (int c = 0; c < kPpuSeamCols; c++) {
      int tx = tx0 + c, cx = tx >> 1;
      int area = Seam_AreaAt(cx, cy);
      uint8 src = kPpuSeamNative;
      uint16 tile = 0;
      if (area >= 0 && from_stores) {
        int n = Seam_PpuSource(&sources, area);
        if (n) {
          const SeamStore *st = sources.store[n - 1];
          int cell = st->map16[(cy - Seam_AreaY0(area)) * 64 + cx - Seam_AreaX0(area)];
          tile = map8[cell * 4 + (ty & 1) * 2 + (tx & 1)];
          src = n;
        }
      } else if (area >= 0 && Seam_InWindow(cx, cy)) {
        tile = map8[dung_bg2[Seam_Slot(cx, cy)] * 4 + (ty & 1) * 2 + (tx & 1)];
        src = 0;
        if (area != cur) {
          int n = Seam_PpuSource(&sources, area);
          src = n ? n : kPpuSeamNative;
        }
      }
      ppu->seamTiles[r][c] = tile;
      ppu->seamTileSrc[r][c] = src;
    }
  }
  // The pyramid (0x5b) shows a sky on BG1 through the subscreen, with color math on the
  // backdrop, while the game has its setup (TS has BG1). Then the sky must not show in the
  // backdrop pixels of other areas. Elsewhere in the Dark World BG1 holds the same overlay but
  // does not show, so the PPU draws the sky into the pyramid's backdrop pixels.
  // The game's sky scroll depends on Link's path (an edge scroll into the pyramid resets it),
  // so it would jump when the pyramid shows before Link is in it. The picture uses the scroll
  // that Overworld_SetFixedColAndScroll gives on a map load instead, a function of the camera
  // held in the pyramid's camera range (x 0x600-0x900, y 0x600-0x920). Past the range the sky
  // moves with the world.
  if ((cur & 0x40) && (cur & 0x3f) != 0 && Seam_Overlay(cur) == 0x96) {
    for (int k = 0; k < sources.n; k++) {
      if (sources.store[k]->area == 0x5b)
        ppu->seamSkySrc = k + 1;
    }
    ppu->seamSkyHere = (ppu->screenEnabled[1] & 1) && (cur == 0x5b || ppu->seamSkySrc != 0);
    ppu->seamSkyKeep = ppu->seamSkySrc ? 1 << (ppu->seamSkySrc - 1) : 0;
    int cx = IntMax(IntMin(sx, 0x900), 0x600), cy = IntMax(IntMin(sy, 0x920), 0x600);
    int d = cy - 0x600;
    ppu->seamSkyScrollX = sx - ((cx - 0x778) >> 1);
    ppu->seamSkyScrollY = (d < 0x180 ? 0x600 + (d >> 1) : 0x6c0) + sy - cy;
    if (ppu->seamSkyHere) {
      ppu->bgLayer[0].hScroll = ppu->seamSkyScrollX;
      ppu->bgLayer[0].vScroll = ppu->seamSkyScrollY;
    }
  }
  // Death Mountain shows clouds on BG1 through the subscreen, added to its black backdrop
  // (Overworld_SetFixedColAndScroll). The backdrop of other areas must not get them, except
  // where that area is Death Mountain too (Z-13).
  if (Seam_IsDeathMountain(cur) && (ppu->screenEnabled[1] & 1)) {
    ppu->seamSkyHere = true;
    for (int k = 0; k < sources.n; k++) {
      if (Seam_IsDeathMountain(sources.store[k]->area))
        ppu->seamSkyKeep |= 1 << k;
    }
  }
  // Sprites of other areas draw with their area's sprite tiles and colors.
  memset(ppu->seamObjSrc, 0, sizeof(ppu->seamObjSrc));
  if (ppu->objTileAdr2 == kSeamObjChrFirst) {
    for (int i = 0; i < 128; i++) {
      int area = g_seam_oam_owner[i];
      if (area != 0xff && area != cur)
        ppu->seamObjSrc[i] = Seam_PpuSource(&sources, area);
    }
  }
  // The animated tiles move on: the ones on screen when the area has the same sheet, else the
  // same frame of its own.
  int frame = (animated_tile_data_src - kSeamAnimRam) / 0x400;
  for (int k = 0; k < sources.n; k++) {
    SeamStore *st = sources.store[k];
    uint16 *dst = &st->chr[kSeamAnimChr - kSeamChrFirst];
    if (st->anim_sheet == Seam_AnimSheet(cur))
      memcpy(dst, &g_zenv.vram[kSeamAnimChr], sizeof(st->anim[0]));
    else if ((unsigned)frame < kSeamAnimFrames)
      memcpy(dst, st->anim[frame], sizeof(st->anim[0]));
  }
  bool flash = Seam_BgFlashes(ppu);
  for (int k = 0; k < sources.n; k++) {
    SeamStore *st = sources.store[k];
    Seam_GameOverColors(st->gfx.cgram, st->bg_cgram);
    // The colors of the flash: the backdrop (black stays black) and the BG palettes, not the HUD's.
    for (int c = 0; flash && c < 128; c = c ? c + 1 : 0x20) {
      if (c != 0 || st->bg_cgram[0] != 0)
        st->gfx.cgram[c] = Filter_Majorly_Whiten_Color(st->bg_cgram[c]);
    }
    memcpy(st->gfx.objCgram, &ppu->cgram[128], sizeof(st->gfx.objCgram));
    for (int c = 1; c < 8; c++) {
      st->gfx.objCgram[0x50 + c] = st->obj_cgram[0x50 + c];  // Sp5L
      st->gfx.objCgram[0x60 + c] = st->obj_cgram[0x60 + c];  // Sp6L
    }
  }
  ppu->seamObjChrFirst = kSeamObjChrFirst;
  ppu->seamObjChrEnd = kSeamObjChrEnd;
  ppu->seamLayer = 2;
  ppu->seamScrollX = sx;
  ppu->seamScrollY = sy;
  ppu->seamTileX = tx0;
  ppu->seamTileY = ty0;
  ppu->seamChrFirst = kSeamChrFirst;
  ppu->seamChrEnd = kSeamChrEnd;
}

void Seamless_OnStateLoaded(void) {
  // The window in RAM holds the newest cells. The stores are made again from the game data.
  Seam_DropStores();
  g_seam_keep_stores = false;
  // In an edge scroll (submodules 1 to 8, or 13 to 22 with the mosaic) the zoomed view draws
  // from the stores, so they are made again too. Before the new map loads (submodule 3 or 17)
  // the map load must keep them.
  int sub = submodule_index;
  g_seam_scroll_stores = main_module_index == 9 && ((sub >= 1 && sub <= 8) || (sub >= 13 && sub <= 22));
  g_seam_keep_stores = g_seam_scroll_stores && (sub <= 3 || (sub >= 13 && sub <= 17));
  Seamless_OnOamCleared();
}
