// Modern mode: shared hooks and the overlay that draws on top of the PPU frame.
// The overlay only reads game state (RAM, VRAM, CGRAM). It never changes it,
// so it can't affect game behavior, snapshots or replays.
#include <math.h>
#include <string.h>
#include "modern.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "snes/ppu.h"
#include "seamless.h"
#include "dungeon.h"
#include "load_gfx.h"
#include "messaging.h"
#include "secrets.h"
#include "modern_slot.h"
#include "hud.h"
#include "config.h"

bool Modern_HoldsGameLoop() {
  if (DetailedMap_HoldsGame())
    return true;
  if (itembar_state) {
    if (!ItemBar_IsOpen()) {
      // The bar was open but the game left player control. Close it.
      itembar_state = 0;
      itembar_flags = 0;
      return false;
    }
    ItemBar_Update();
    return true;
  }
  return false;
}

void Modern_BeforeFrame() {
  ModernSlot_Update();
  ModernFiles_BeforeFrame();
  Horse_BeforeFrame();
  LockOn_BeforeFrame();
  FastTravel_BeforeFrame();
}

void Modern_AfterFrame() {
  Secrets_Update();
  SecretGem_AfterFrame();
  if (enhanced_features1 & kFeatures1_DetailedMap)
    DetailedMap_Record();
  FastTravel_AfterFrame();
  LockOn_AfterFrame();
  Jump_AfterFrame();
  Earned_AfterFrame();
  Horse_AfterFrame();
  ModernFiles_AfterFrame();
}

static const uint16 kHudLifeLabel[6] = { 0x288b, 0x288f, 0x24ab, 0x24ac, 0x688f, 0x688b };

bool ModernHud_Visible() {
  return memcmp(&g_zenv.ppu->vram[0x6040 + 22], kHudLifeLabel, sizeof(kHudLifeLabel)) == 0;
}

// Minimal HUD (key MinimalHud): the HUD slides up out of the view while nothing on it
// changes, and slides back down when something does: the hearts, magic, rupees, bombs,
// arrows, keys or the item. It stays while health is low (the low health beep), while the
// item bar is open, and outside normal play (menus, text). It only moves the HUD rows in the
// PPU (hudShiftY), so it needs the optimized renderer. It is updated as each frame is drawn
// and changes no RAM.
enum {
  kMinimalHud_ShowFrames = 180,  // the HUD stays 3 seconds after a change
  kMinimalHud_Height = 64,       // the HUD rows end at line 64
};
static struct {
  uint8 values[11];
  uint8 timer, slide;
} g_minimal_hud;

static void MinimalHud_Update() {
  if (!(enhanced_features1 & kFeatures1_MinimalHud) ||
      !(g_zenv.ppu->renderFlags & kPpuRenderFlags_NewRenderer)) {
    g_minimal_hud.timer = g_minimal_hud.slide = 0;
    return;
  }
  uint8 v[11] = {
    link_health_current, link_health_capacity, link_magic_power,
    link_rupees_goal, link_rupees_goal >> 8, link_rupees_actual, link_rupees_actual >> 8,
    link_item_bombs, link_num_arrows, link_num_keys, hud_cur_item,
  };
  bool play = main_module_index == 7 || main_module_index == 9;
  if (memcmp(v, g_minimal_hud.values, sizeof(v)) != 0 || !play || ItemBar_IsOpen() || Hud_HealthIsLow())
    g_minimal_hud.timer = kMinimalHud_ShowFrames;
  else if (g_minimal_hud.timer)
    g_minimal_hud.timer--;
  memcpy(g_minimal_hud.values, v, sizeof(v));
  int slide = g_minimal_hud.slide;
  g_minimal_hud.slide = g_minimal_hud.timer ? IntMax(slide - 8, 0) : IntMin(slide + 2, kMinimalHud_Height);
}

int ModernHud_Slide() {
  return g_minimal_hud.slide;
}

// The HUD is 165 BG3 tilemap entries at VRAM 0x6040: rows 2 to 7 of the tilemap at 0x6000.
// Columns 0-19 hold the magic meter, the item box and the counters. Columns 20-31 hold LIFE
// and the hearts. The game shows the HUD only while that tilemap holds it, so check for the
// LIFE label, which never changes.
// Where pixel (0, 0) of the SNES screen is in the frame that the player sees. After a seamless
// door it can be above or left of the frame.
static int g_zoom_origin[2];

void ModernHud_ConfigurePpu() {
  Ppu *ppu = g_zenv.ppu;
  ppu->hudSplitCol = 0;
  ppu->hudShiftY = 0;
  ppu->hudRowEnd = 0;
  MinimalHud_Update();
  // A zoomed view has lines above the SNES screen: the HUD moves up to the top of the view.
  // The minimal HUD moves it further up, out of the view.
  bool split = (enhanced_features1 & kFeatures1_WidescreenHud) && ppu->extraLeftRight != 0;
  int shift = g_zoom_origin[1] + g_minimal_hud.slide;
  // Text in the middle of the frame moves the rest of BG3: the PPU has to know the HUD rows.
  bool text = (ppu->textShiftX | ppu->textShiftY) != 0;
  if ((!split && !shift && !text) || !ModernHud_Visible())
    return;
  ppu->hudTilemapAdr = 0x6000;
  ppu->hudRowFirst = 2;
  ppu->hudRowEnd = 8;
  ppu->hudSplitCol = split ? 20 : 0;
  ppu->hudShiftY = shift;
}

void ModernOverlay_Draw(uint8 *pixels, int pitch, int width, int height, int scale) {
  if (enhanced_features1 == 0)
    return;
  OverlayCtx ctx = { pixels, pitch, width, height, scale, 0, width };
  SecretGem_Draw(&ctx);
  LockOn_Draw(&ctx);
  if (ItemBar_IsOpen())
    ItemBar_Draw(&ctx);
  else
    ItemBar_ResetDrawing();
}

static inline uint32 BlendPixel(uint32 dst, uint32 src, int alpha) {
  if (alpha >= 256)
    return src;
  uint32 rb = ((src & 0xff00ff) * alpha + (dst & 0xff00ff) * (256 - alpha)) >> 8;
  uint32 g = ((src & 0xff00) * alpha + (dst & 0xff00) * (256 - alpha)) >> 8;
  return (rb & 0xff00ff) | (g & 0xff00);
}

static void PutPixel(OverlayCtx *ctx, int x, int y, uint32 color, int alpha) {
  if (x < ctx->clip_x0 || x >= ctx->clip_x1 || y < 0 || y >= ctx->height)
    return;
  int s = ctx->scale;
  uint8 *row = ctx->pixels + (size_t)y * s * ctx->pitch + (size_t)x * s * 4;
  for (int j = 0; j < s; j++, row += ctx->pitch) {
    uint32 *p = (uint32 *)row;
    for (int i = 0; i < s; i++)
      p[i] = BlendPixel(p[i], color, alpha);
  }
}

void Overlay_FillRect(OverlayCtx *ctx, int x, int y, int w, int h, uint32 color, int alpha) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      PutPixel(ctx, x + i, y + j, color, alpha);
}

void Overlay_FrameRect(OverlayCtx *ctx, int x, int y, int w, int h, int t, uint32 color, int alpha) {
  Overlay_FillRect(ctx, x, y, w, t, color, alpha);
  Overlay_FillRect(ctx, x, y + h - t, w, t, color, alpha);
  Overlay_FillRect(ctx, x, y + t, t, h - 2 * t, color, alpha);
  Overlay_FillRect(ctx, x + w - t, y + t, t, h - 2 * t, color, alpha);
}

uint32 Overlay_CgramToXrgb(uint16 c) {
  uint32 r = c & 0x1f, g = (c >> 5) & 0x1f, b = (c >> 10) & 0x1f;
  r = r << 3 | r >> 2;
  g = g << 3 | g >> 2;
  b = b << 3 | b >> 2;
  return r << 16 | g << 8 | b;
}

void Overlay_DrawBg3Tile(OverlayCtx *ctx, int x, int y, uint16 entry) {
  Ppu *ppu = g_zenv.ppu;
  int tile = entry & 0x3ff, pal = (entry >> 10) & 7;
  bool hflip = (entry & 0x4000) != 0, vflip = (entry & 0x8000) != 0;
  const uint16 *data = &ppu->vram[(ppu->bgLayer[2].tileAdr + tile * 8) & 0x7fff];
  for (int row = 0; row < 8; row++) {
    uint16 bits = data[vflip ? 7 - row : row];
    for (int col = 0; col < 8; col++) {
      int bit = hflip ? col : 7 - col;
      int idx = (bits >> bit & 1) | (bits >> (bit + 8) & 1) << 1;
      if (idx != 0)
        PutPixel(ctx, x + col, y + row, Overlay_CgramToXrgb(ppu->cgram[pal * 4 + idx]), 256);
    }
  }
}

// 3x5 font. Each character is 5 rows of 3 bits.
static const uint8 kOverlayFont[36][5] = {
  {2, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {3, 4, 4, 4, 3}, {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7},  // A-E
  {7, 4, 6, 4, 4}, {3, 4, 5, 5, 3}, {5, 5, 7, 5, 5}, {7, 2, 2, 2, 7}, {1, 1, 1, 5, 2},  // F-J
  {5, 5, 6, 5, 5}, {4, 4, 4, 4, 7}, {5, 7, 7, 5, 5}, {6, 5, 5, 5, 5}, {2, 5, 5, 5, 2},  // K-O
  {6, 5, 6, 4, 4}, {2, 5, 5, 6, 3}, {6, 5, 6, 5, 5}, {3, 4, 2, 1, 6}, {7, 2, 2, 2, 2},  // P-T
  {5, 5, 5, 5, 7}, {5, 5, 5, 5, 2}, {5, 5, 7, 7, 5}, {5, 5, 2, 5, 5}, {5, 5, 2, 2, 2},  // U-Y
  {7, 1, 2, 4, 7},                                                                      // Z
  {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {6, 1, 2, 4, 7}, {6, 1, 2, 1, 6}, {5, 5, 7, 1, 1},  // 0-4
  {7, 4, 6, 1, 6}, {3, 4, 7, 5, 7}, {7, 1, 2, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 6},  // 5-9
};

void Overlay_DrawChar(OverlayCtx *ctx, int x, int y, char c, uint32 color) {
  int i = (c >= 'A' && c <= 'Z') ? c - 'A' : (c >= '0' && c <= '9') ? c - '0' + 26 : -1;
  if (i < 0)
    return;
  for (int row = 0; row < 5; row++)
    for (int col = 0; col < 3; col++)
      if (kOverlayFont[i][row] >> (2 - col) & 1)
        PutPixel(ctx, x + col, y + row, color, 256);
}

// ---- Zoom out (key ZoomOut)
// Outdoors the PPU draws a bigger view: g_zoom.side more pixels on each side and g_zoom.top
// and g_zoom.bottom more lines. The game still runs its 256x224 camera in the middle of it.
// Only the ranges where sprites live and wake up grow (Screen_RangeX/Y), so that the bigger
// view shows them. Indoors the view shows the room (Zoom_RoomView).
//
// The player can change the zoom while playing (Zoom_Key): in steps of 25 percent, from the
// normal screen (100) to 200. The view glides to the new size, in equal ratios per frame as
// the detailed map's zoom does, so g_zoom changes between frames. Each frame takes g_zoom as
// it is. The change is not saved: the next start uses ZoomOut again.

enum { kZoom_Max = 200, kZoom_Step = 25 };

ZoomView g_zoom;
static float g_zoom_now;   // the percent the view has now
static int g_zoom_target;  // the percent the view glides to
static int g_zoom_home;    // the percent of the config

// The side space and the lines above (and below) the SNES screen of a view at |percent|.
static void Zoom_ViewAt(float percent, int *side, int *top) {
  *side = *top = 0;
  if (percent <= 100)
    return;
  int t = IntMin((int)((224 * percent / 100 - 224) / 2), kPpuExtraTopMax);
  int height = 224 + 2 * t;
  // The same shape as the normal screen.
  int s = ((256 + 2 * g_zoom.native_side) * height / g_zoom.native_height - 256) / 2;
  *side = IntMin(s, kPpuViewSideMax);
  *top = t;
}

static void Zoom_SetPercent(float percent) {
  Zoom_ViewAt(percent, &g_zoom.side, &g_zoom.top);
  g_zoom.bottom = g_zoom.top;
}

void Zoom_Setup(int native_side, int native_height, int percent) {
  g_zoom.native_side = native_side;
  g_zoom.native_height = native_height;
  g_zoom_home = g_zoom_target = IntMax(percent, 100);
  g_zoom_now = g_zoom_target;
  Zoom_SetPercent(g_zoom_now);
}

// The live zoom needs the seamless overworld, as the zoom does.
static bool Zoom_CanChange(void) {
  return (g_wanted_zelda_features1 & kFeatures1_SeamlessOverworld) != 0;
}

void Zoom_Key(int dir) {
  if (DetailedMap_IsOpen()) {
    DetailedMap_ZoomKey(-dir);
    return;
  }
  if (!Zoom_CanChange())
    return;
  int t = g_zoom_target;
  if (dir == 0)
    t = g_zoom_home;
  else if (dir > 0)  // the next step up, also from a percent between steps
    t = (t / kZoom_Step + 1) * kZoom_Step;
  else
    t = ((t + kZoom_Step - 1) / kZoom_Step - 1) * kZoom_Step;
  g_zoom_target = IntMin(IntMax(t, 100), kZoom_Max);
}

// Select with L or R. The game does not see Select while it is held, because the game opens
// its save menu as soon as Select is down. When Select comes up and no L or R came, the game
// gets a short Select press then. An L or R that zoomed stays hidden until it comes up, so it
// does not use the item on that button or lock on.
enum { kPad_Select = 1 << 2, kPad_L = 1 << 10, kPad_R = 1 << 11, kZoom_SelectTap = 4 };
static int g_zoom_pad_last, g_zoom_pad_hidden, g_zoom_select_tap;
static bool g_zoom_select_used;

int Zoom_SelectButtons(int input, bool on) {
  if (!on || !Zoom_CanChange()) {
    g_zoom_pad_last = g_zoom_pad_hidden = g_zoom_select_tap = 0;
    g_zoom_select_used = false;
    return input;
  }
  int pressed = input & ~g_zoom_pad_last;
  bool select_up = (g_zoom_pad_last & ~input & kPad_Select) != 0;
  g_zoom_pad_last = input;
  if (input & kPad_Select) {
    if (pressed & (kPad_L | kPad_R)) {
      Zoom_Key(pressed & kPad_R ? -1 : 1);
      g_zoom_select_used = true;
      g_zoom_pad_hidden |= pressed & (kPad_L | kPad_R);
    }
  } else if (select_up) {
    if (!g_zoom_select_used)
      g_zoom_select_tap = kZoom_SelectTap;
    g_zoom_select_used = false;
  }
  g_zoom_pad_hidden &= input;
  input &= ~(kPad_Select | g_zoom_pad_hidden);
  if (g_zoom_select_tap) {
    g_zoom_select_tap--;
    input |= kPad_Select;
  }
  return input;
}

void Zoom_Animate(void) {
  if (g_zoom_now != g_zoom_target) {
    float now = expf(logf(g_zoom_now) + (logf((float)g_zoom_target) - logf(g_zoom_now)) * 0.25f);
    if (fabsf(now / g_zoom_target - 1) < 0.003f)
      now = (float)g_zoom_target;
    // A growing view gets at most 6 percent a frame (about 13 pixels on a side). At the
    // world's edge the camera moves away from the edge as fast (OwCam_PanAxis), so the view
    // does not show past it.
    now = fminf(now, g_zoom_now + 6);
    g_zoom_now = now;
    Zoom_SetPercent(now);
  }
  // The zoom's feature bit (the sprite ranges, the OAM positions) is on while the view is
  // bigger than the screen, or is about to be. At rest it is the bit of the config.
  if (Zoom_CanChange()) {
    bool on = g_zoom_now > 100 || g_zoom_target > 100;
    g_wanted_zelda_features1 = g_wanted_zelda_features1 & ~kFeatures1_ZoomOut | (on ? kFeatures1_ZoomOut : 0);
  }
}

bool Zoom_Gliding(void) {
  return g_zoom_now != g_zoom_target;
}

void Zoom_LargestFrame(int *width, int *height) {
  int side, top;
  Zoom_ViewAt(Zoom_CanChange() ? kZoom_Max : g_zoom_home, &side, &top);
  *width = 256 + 2 * side;
  *height = 224 + 2 * top;
}

bool Zoom_Active(void) {
  if (g_zoom.top == 0 || !(enhanced_features1 & kFeatures1_ZoomOut))
    return false;
  if (player_is_indoors)
    return (enhanced_features1 & kFeatures1_SeamlessOverworld) && main_module_index == 7;
  return Seamless_Active();
}

bool Zoom_FrameIsZoomed(uint32 render_flags) {
  // The zoomed view needs the seamless overworld, which draws the world past the 512 pixels
  // of the BG tilemap. The zoom is for the whole game, so indoors needs it too.
  if (g_zoom.top == 0 || !(enhanced_features1 & kFeatures1_ZoomOut) ||
      !(enhanced_features1 & kFeatures1_SeamlessOverworld) ||
      !(render_flags & kPpuRenderFlags_NewRenderer) || g_zenv.ppu->mode != 1)
    return false;
  int mod = main_module_index == 14 ? saved_module_for_menu : main_module_index;
  if (player_is_indoors) {
    // The dungeon map draws its own picture on the BG layers (map steps 1 to 7). Steps 0 and
    // 8 fade the room out and in.
    if (main_module_index == 14 && submodule_index == 3 &&
        overworld_map_state >= 1 && overworld_map_state <= 7)
      return false;
    // 19 and 22 are the boss victory (the spin and the fade out).
    return mod == 7 || (mod >= 15 && mod <= 19) || mod == 22;
  }
  if (BYTE(overworld_screen_index) >= 0x80)
    return false;
  return mod == 9 || mod == 15 || mod == 16 || mod == 17 || mod == 18;
}

void Zoom_FrameSize(uint32 render_flags, int *width, int *height) {
  if (Zoom_FrameIsZoomed(render_flags)) {
    *width = 256 + 2 * g_zoom.side;
    *height = 224 + g_zoom.top + g_zoom.bottom;
  } else {
    *width = 256 + 2 * g_zoom.native_side;
    *height = g_zoom.native_height;
  }
}

int Screen_RangeX(void) {
  if (Zoom_Active())
    return (g_zoom.side + 15) & ~15;
  return (enhanced_features0 & kFeatures0_ExtendScreen64) ? 0x40 : 0;
}

int Screen_RangeY(void) {
  return Zoom_Active() ? (g_zoom.top + 15) & ~15 : 0;
}

// Zoom out indoors. The view shows the room as far as the game's camera can go in it: the
// camera range [lo, hi] of each axis (room_bounds), plus the SNES screen. A room smaller than
// the view sits in its middle; in a bigger room the view follows the camera and stops at the
// room's edges. Past an edge where the player has seen what lies beyond (the rooms around the
// view, below), the view goes on and follows Link as the camera would. Only the picture
// changes: the game's camera stays where it is, and the SNES screen sits off the middle of the
// frame (the PPU's frameShiftX, and more lines above it than below or the other way round).
// Game logic only gets the wider sprite ranges (Screen_Range).
//
// A room is a 512x512 block of the BG tilemap. During a scroll to another room the tilemap
// holds parts of both rooms, because the game uploads the new room a quarter at a time
// (Dungeon_PrepareNextRoomQuadrantUpload), so the view shows only the parts that are there.
typedef struct ZoomRoom {
  bool on;           // the last drawn frame was zoomed indoors
  int lo[2], hi[2];  // the camera ranges it showed, x and y
  int shown_lo[2], shown_hi[2];  // Zoom_ShownRange, joined with the last room's in a scroll
  int d[2];          // the middle of the view, from the middle of the SNES screen
  int cam[2];        // the game's camera
  int link[2];       // Link's place
} ZoomRoom;
static ZoomRoom g_zoom_room;
static const int kZoomScreen[2] = { 256, 224 };

static int Zoom_Ext(int a) {
  return a ? g_zoom.top : g_zoom.side;
}

// A room that the game is still uploading (stairs, falls) shows the SNES screen only.
static bool Zoom_RoomLoading(void) {
  return dung_cur_quadrant_upload != 16 && !(main_module_index == 7 && submodule_index == 2);
}

// The camera ranges of the room (the game's camera limits), with the camera in them. The lamp's
// light covers the SNES screen only.
static void Zoom_RoomRanges(const int cam[2], int lo[2], int hi[2]) {
  int qx = quadrant_fullsize_x >> 1, qy = quadrant_fullsize_y >> 1;
  lo[0] = room_bounds_x.v[qx], hi[0] = room_bounds_x.v[qx + 2];
  lo[1] = room_bounds_y.v[qy], hi[1] = room_bounds_y.v[qy + 2];
  for (int a = 0; a < 2; a++) {
    if (Dungeon_LampLightShows())
      lo[a] = hi[a] = cam[a];
    lo[a] = IntMin(lo[a], cam[a]), hi[a] = IntMax(hi[a], cam[a]);
  }
}

// The camera position in the middle of the view, for the camera range [lo, hi].
static int Zoom_ViewCamera(int cam, int lo, int hi, int ext) {
  if (hi - lo <= 2 * ext)
    return (lo + hi) >> 1;
  return IntMin(IntMax(cam, lo + ext), hi - ext);
}

// The part of axis |a| that the BG tilemap holds for the current room, as a camera range.
static void Zoom_TilemapRange(int a, int cam, int *lo, int *hi) {
  int mid = cam + kZoomScreen[a] / 2;
  int start = mid & ~511, end = start + 512;
  // During a scroll to another room: only the halves next to the edge between the rooms
  // (|edge|) are in the tilemap, then both, then the new room's half (see
  // Module07_02_SupertileTransition).
  if (main_module_index == 7 && submodule_index == 2 && (overworld_screen_transition >= 2) == (a == 0)) {
    int edge = (mid + 256) & ~511, step = subsubmodule_index;
    if (step >= 7 && step <= 8)
      start = edge - 256, end = edge + 256;
    else if (step >= 4 && step <= 11)
      start = (edge == start) ? start : start + 256, end = start + 256;
  }
  // SNES line l shows BG row vScroll + l, so the lowest line shows one row more.
  *lo = start, *hi = end - kZoomScreen[a] - a;
}

// How far the middle of the view can be from the middle of the SNES screen: enough to follow
// Link through the edge of a room, where the camera stops up to 152 pixels before him. The
// view then need not hold the whole SNES screen (see ZeldaDrawPpuFrame).
enum { kZoomMaxShift = 160 };

// A seamless door (SeamDoor in dungeon.c) moves the camera to the new side in one frame, and
// the view keeps its place. So for a while the view can be further from the SNES screen: as
// far as the bigger frame of ZeldaDrawPpuFrame reaches.
static int Zoom_MaxCarry(int a) {
  return a ? g_zoom.top + 256 : kPpuExtraLeftRight - g_zoom.side;
}

static bool Zoom_InSeamDoor(void) {
  return main_module_index == 7 && submodule_index == kDungeonSubmodule_SeamDoor;
}

static bool Zoom_OnFloor(const uint8 *floor, int room) {
  return floor && room < 0x100 && room != 0x0f && memchr(floor, room, 25) != NULL;
}

// Whether the frame can show the rooms around the view (RAM only): in a dungeon room that is
// lit and loaded. Not in houses and caves: rooms next to each other there need not be connected.
static bool Zoom_CanShowAround(void) {
  return dungeon_room_index < 0x100 && cur_palace_index_x2 < 28 && !dung_want_lights_out &&
         !Dungeon_LampLightShows() && !Zoom_RoomLoading();
}

// Three halls go on over several rooms with no wall or door between them: all the open edges
// between rooms in the game. As boxes of quadrants.
static const struct { uint8 hall, first[2], last[2]; } kZoomHalls[] = {
  { 1, { 2, 16 }, { 5, 17 } }, { 1, { 4, 15 }, { 5, 15 } },  // Hyrule Castle: 81, 82; 72
  { 2, { 7, 15 }, { 10, 17 } },  // the Desert Palace: 73, 74, 75, 83, 84, 85
  { 3, { 9, 13 }, { 10, 13 } },  // Thieves' Town: 64, 65
};

// The hall that quadrant (qx, qy) belongs to, 0 for none.
static int Zoom_HallAt(int qx, int qy) {
  for (int i = 0; i < countof(kZoomHalls); i++)
    if (qx >= kZoomHalls[i].first[0] && qx <= kZoomHalls[i].last[0] &&
        qy >= kZoomHalls[i].first[1] && qy <= kZoomHalls[i].last[1])
      return kZoomHalls[i].hall;
  return 0;
}

static int Zoom_LinkHall(void) {
  return Zoom_HallAt((link_x_coord + 8) >> 8, (link_y_coord + 12) >> 8);
}

// Whether quadrant (qx, qy) is open to Link: in the hall that he is in, or on the other side of
// the door that he stands in (1 is a door up or down, 2 to the side). So the way through a door
// is smooth: the view starts to move at the first step into it.
static bool Zoom_QuadrantOpen(int qx, int qy) {
  int x = link_x_coord + 8, y = link_y_coord + 12, door = is_standing_in_doorway, hall = Zoom_LinkHall();
  return hall && hall == Zoom_HallAt(qx, qy) ||
         door == 1 && qx == x >> 8 && (qy == (y - 64) >> 8 || qy == (y + 64) >> 8) ||
         door == 2 && qy == y >> 8 && (qx == (x - 64) >> 8 || qx == (x + 64) >> 8);
}

// The quadrants of room |n| that the player has seen (8 top left, 4 top right, 2 and 1 below):
// the ones the save game marks as visited, of rooms on the current room's floor of the dungeon
// map (|floor|), and the ones open to Link.
static int Zoom_SeenQuadrants(int n, const uint8 *floor) {
  if (n != dungeon_room_index && (!Zoom_OnFloor(floor, dungeon_room_index) || !Zoom_OnFloor(floor, n)))
    return 0;
  int quads = save_dung_info[n] & 15;
  // (A seamless door has the new room's number one frame before its data.)
  if (n == dungeon_room_index && !(Zoom_InSeamDoor() && subsubmodule_index < 2))
    quads |= dung_quadrants_visited & 15;
  for (int i = 0; i < 4; i++)
    if (Zoom_QuadrantOpen((n & 15) * 2 + (i & 1), (n >> 4) * 2 + (i >> 1)))
      quads |= 8 >> i;
  return quads;
}

// Whether the frame shows quadrant (qx, qy) of the dungeon, 256x256 pixels each: seen, and of a
// room that makes a picture (lit, with the current room's BG graphics, see ZoomPic_Build).
static bool Zoom_QuadrantShows(int qx, int qy) {
  if ((unsigned)qx >= 32 || (unsigned)qy >= 32)
    return false;
  int n = (qy >> 1) * 16 + (qx >> 1);
  if (!(Zoom_SeenQuadrants(n, GetDungmapFloorRooms()) & (8 >> ((qy & 1) * 2 + (qx & 1)))))
    return false;
  const uint8 *hdr = GetRoomHeaderPtr(n);
  return n == dungeon_room_index || (!(hdr[0] & 1) && hdr[2] == aux_tile_theme_index);
}

// How far the view can go, as camera ranges: the room's own |lo| and |hi| (in a hall, the whole
// hall's), and on over the quadrants next to it that show. One that shows counts for the whole
// edge, so the view does not slide as Link walks along the edge past one that does not. Returns
// whether that is past an edge of the room, a bit for each axis.
static int Zoom_ShownRange(const int lo[2], const int hi[2], int shown_lo[2], int shown_hi[2]) {
  int first[2], last[2], past = 0;
  for (int a = 0; a < 2; a++) {
    shown_lo[a] = lo[a], shown_hi[a] = hi[a];
    first[a] = lo[a] >> 8, last[a] = (hi[a] + kZoomScreen[a] - 1) >> 8;
  }
  if (!Zoom_CanShowAround())
    return 0;
  for (int i = 0, hall = Zoom_LinkHall(); i < countof(kZoomHalls); i++)
    for (int a = 0; a < 2 && kZoomHalls[i].hall == hall; a++) {
      first[a] = IntMin(first[a], kZoomHalls[i].first[a]);
      last[a] = IntMax(last[a], kZoomHalls[i].last[a]);
    }
  for (int a = 0; a < 2; a++) {
    int from = first[a], to = last[a];
    for (int i = first[!a]; i <= last[!a]; i++) {
      for (int q = first[a] - 1; a ? Zoom_QuadrantShows(i, q) : Zoom_QuadrantShows(q, i); q--)
        from = IntMin(from, q);
      for (int q = last[a] + 1; a ? Zoom_QuadrantShows(i, q) : Zoom_QuadrantShows(q, i); q++)
        to = IntMax(to, q);
    }
    shown_lo[a] -= ((lo[a] >> 8) - from) * 256;
    shown_hi[a] += (to - ((hi[a] + kZoomScreen[a] - 1) >> 8)) * 256;
    past |= (shown_lo[a] < lo[a] || shown_hi[a] > hi[a]) << a;
  }
  return past;
}

// Where the camera would be on axis |a| without the room's edges. The camera keeps Link in a
// band 2 pixels wide (camera_x/y_coord_scroll_low/hi, in room pixels; Dungeon_HandleCamera) and
// stops at the edges, so Link's distance past the band is how far it would go on. During a
// scroll the band is already the next room's, so a fixed band stands in for it: 127 to 129
// pixels from the left of the SNES screen, 104 to 122 lines from the top.
static int Zoom_FollowCamera(int a, int cam) {
  int z = a && allow_scroll_z && link_z_coord != 0xffff ? link_z_coord : 0;
  int link = (uint16)((a ? link_y_coord : link_x_coord) - z), add = a ? 12 : 8;
  int pos, low, high;
  if (main_module_index == 7 && (submodule_index == 1 || submodule_index == 2)) {
    pos = link + add - cam;
    low = a ? 104 : 127, high = a ? 122 : 129;
  } else {
    // In a seamless door Link is still on the side he leaves: count from the camera's room.
    pos = (Zoom_InSeamDoor() ? (int16)(link - (cam & ~0x1ff)) : (link & 0x1ff)) + add;
    low = a ? camera_y_coord_scroll_low : camera_x_coord_scroll_low;
    high = a ? camera_y_coord_scroll_hi : camera_x_coord_scroll_hi;
  }
  return cam + (pos < low ? pos - low : pos > high ? pos - high : 0);
}

// The camera position in the middle of the view on axis |a|, for the camera range [lo, hi]
// that the view shows: as Zoom_ViewCamera. But when the view can go |past| the room's edges it
// follows Link on, inside the range that shows (Zoom_ShownRange). Within what the PPU can
// shift: from |dmin| to |dmax| pixels from the camera.
static int Zoom_ViewTarget(int a, int cam, int lo, int hi, bool past, int shown_lo, int shown_hi,
                           int dmin, int dmax) {
  int t = past ? Zoom_ViewCamera(Zoom_FollowCamera(a, cam), shown_lo, shown_hi, Zoom_Ext(a)) :
                 Zoom_ViewCamera(cam, lo, hi, Zoom_Ext(a));
  return IntMin(IntMax(t, cam + dmin), cam + dmax);
}

void Zoom_RoomView(bool zoom, int *shift_x, int *shift_y) {
  *shift_x = *shift_y = 0;
  if (!zoom || !player_is_indoors) {
    g_zoom_room.on = false;
    return;
  }
  ZoomRoom *z = &g_zoom_room;
  int cam[2] = { BG2HOFS_copy2, BG2VOFS_copy2 }, lo[2], hi[2], shown_lo[2], shown_hi[2];
  int link[2] = { link_x_coord, link_y_coord };
  Zoom_RoomRanges(cam, lo, hi);
  int past = Zoom_ShownRange(lo, hi, shown_lo, shown_hi);
  bool scroll = main_module_index == 7 && (submodule_index == 1 || submodule_index == 2);
  bool only_screen = Dungeon_LampLightShows() || Zoom_RoomLoading();
  Ppu *ppu = g_zenv.ppu;
  bool snap = !z->on || ppu->forcedBlank || ppu->brightness == 0;
  for (int a = 0; a < 2; a++) {
    if (scroll && z->on)
      shown_lo[a] = IntMin(shown_lo[a], z->shown_lo[a]), shown_hi[a] = IntMax(shown_hi[a], z->shown_hi[a]);
    z->shown_lo[a] = shown_lo[a], z->shown_hi[a] = shown_hi[a];
    // A scroll keeps what the view showed of the room it leaves, while the tilemap has it.
    if (scroll && z->on)
      lo[a] = IntMin(lo[a], z->lo[a]), hi[a] = IntMax(hi[a], z->hi[a]);
    int tlo, thi;
    Zoom_TilemapRange(a, cam[a], &tlo, &thi);
    lo[a] = IntMax(lo[a], tlo), hi[a] = IntMin(hi[a], thi);
    if (only_screen || lo[a] > cam[a] || hi[a] < cam[a])
      lo[a] = hi[a] = cam[a];
    // In a seamless door the camera jumps to the new side and the view stays. It is then
    // further from the camera than normal (|carry|), and comes back as Link walks on.
    int dmax = kZoomMaxShift, carry = snap ? 0 : z->d[a];
    bool door = !snap && Zoom_InSeamDoor();
    if (door)
      carry += z->cam[a] - cam[a];
    carry = IntMin(IntMax(carry, -Zoom_MaxCarry(a)), Zoom_MaxCarry(a));
    int want = Zoom_ViewTarget(a, cam[a], lo[a], hi[a], past >> a & 1, shown_lo[a], shown_hi[a],
                               IntMin(carry, -dmax), IntMax(carry, dmax)) - cam[a];
    // The frame that starts the door has the new side's camera limits and still the old
    // camera: the view only takes Link's step.
    if (door && subsubmodule_index < 2)
      want = carry + link[a] - z->link[a];
    // The view moves to its place at up to 8 pixels a frame, so a change of the room's range
    // (at a scroll, a shutter) does not jump. While Link walks through a door it takes the way
    // through it for that. It never shows more than the ranges allow.
    int most = is_standing_in_doorway && !link_is_running ? 4 : 8;
    z->d[a] = snap ? want : carry + IntMin(IntMax(want - carry, -most), most);
    z->lo[a] = lo[a], z->hi[a] = hi[a], z->cam[a] = cam[a], z->link[a] = link[a];
  }
  z->on = true;
  *shift_x = -z->d[0];
  *shift_y = -z->d[1];
}

bool Zoom_TextInMiddle(void) {
  // The text module (text boxes, the game's menus) and game over (the choice after it).
  return main_module_index == 14 || main_module_index == 18;
}

int Zoom_TextShiftY(void) {
  if (g_zoom.top == 0 || !player_is_indoors || !(enhanced_features1 & kFeatures1_ZoomOut) ||
      !(enhanced_features1 & kFeatures1_SeamlessOverworld) ||
      !(g_zenv.ppu->renderFlags & kPpuRenderFlags_NewRenderer) || Zoom_RoomLoading())
    return 0;
  // Where the view's place settles (RAM only), as in Screen_Range.
  int cam[2] = { BG2HOFS_copy2, BG2VOFS_copy2 }, lo[2], hi[2], shown_lo[2], shown_hi[2];
  Zoom_RoomRanges(cam, lo, hi);
  int past = Zoom_ShownRange(lo, hi, shown_lo, shown_hi);
  return Zoom_ViewTarget(1, cam[1], lo[1], hi[1], past >> 1, shown_lo[1], shown_hi[1],
                         -kZoomMaxShift, kZoomMaxShift) - cam[1];
}

void Zoom_RoomSideSpace(int *left, int *right, int *top, int *bottom) {
  ZoomRoom *z = &g_zoom_room;
  *left = BG2HOFS_copy2 - z->lo[0], *right = z->hi[0] - BG2HOFS_copy2;
  *top = BG2VOFS_copy2 - z->lo[1], *bottom = z->hi[1] - BG2VOFS_copy2;
}

void Screen_Range(int *left, int *right, int *top, int *bottom) {
  if (!(Zoom_Active() && player_is_indoors)) {
    *left = *right = Screen_RangeX();
    *top = *bottom = Screen_RangeY();
    return;
  }
  // Indoors: the part of the room in the view, where the view's place settles.
  int cam[2] = { BG2HOFS_copy2, BG2VOFS_copy2 }, lo[2], hi[2], shown_lo[2], shown_hi[2], r[4];
  Zoom_RoomRanges(cam, lo, hi);
  int past = Zoom_ShownRange(lo, hi, shown_lo, shown_hi);
  for (int a = 0; a < 2; a++) {
    int ext = Zoom_Ext(a);
    int mid = Zoom_ViewTarget(a, cam[a], lo[a], hi[a], past >> a & 1, shown_lo[a], shown_hi[a],
                              -kZoomMaxShift, kZoomMaxShift);
    r[a * 2] = cam[a] - IntMax(lo[a], mid - ext);
    r[a * 2 + 1] = IntMin(hi[a], mid + ext) - cam[a];
  }
  *left = r[0], *right = r[1], *top = r[2], *bottom = r[3];
}

// ---- Zoom out indoors: the rooms around the view
// Where the zoomed view is bigger than the room, the frame shows the rooms around it, as far
// as the player has seen them: the quadrants that the save game marks as visited
// (save_dung_info bits 0-3), of the rooms on the same floor of the same dungeon (the floor
// layout of the dungeon map). They fill what was black around the room (Ppu.outsideFill), and
// the view can follow Link past the room's edges into them (Zoom_ViewTarget). They show no
// sprites.
//
// A room becomes a picture once. The game's room loader runs on RAM, which is put back after,
// and a small BG renderer turns the room's BG1 and BG2 tilemaps into CGRAM indexes for the
// main and the sub screen, with the room's own layers and color math. The colors come from
// CGRAM when the frame draws, so the fades of the room in the view apply to the pictures too.
// (The rooms next to each other on a floor all have the same BG palette; a room with another
// one would not show.) The current room's picture comes from its live tilemaps, so the parts
// of it outside the view show what changed in it.
enum { kZoomPics = 12, kZoomPicSide = 512 };
typedef struct ZoomPic {
  bool used, empty;  // empty: the room does not show (dark, or other BG graphics)
  uint8 pal;         // the room's palette_main_indoors
  uint8 math;        // the room's CGADSUB
  uint16 room;
  uint32 key, last_use;
  uint8 main[kZoomPicSide * kZoomPicSide];  // CGRAM index on the main screen, bit 7 = color math
  // CGRAM index on the sub screen, 0 = none. Bit 7 = the main screen pixel is of a tile with
  // priority (a door frame, which covers Link).
  uint8 sub[kZoomPicSide * kZoomPicSide];
} ZoomPic;
static ZoomPic g_zoom_pics[kZoomPics];
static uint8 g_zoom_ram_copy[0x20000];
static uint32 g_zoom_pic_clock;

// What the frame shows outside the shown space: the 3x3 rooms around the current one.
typedef struct ZoomOutside {
  int cam_x, cam_y;   // the dungeon pixel at SNES screen (0, 0)
  int view_left;      // the frame x of SNES screen x 0
  int col, row;       // the current room's place in the dungeon
  const ZoomPic *pic[3][3];
  uint8 quads[3][3];  // the quadrants that show: 8 top left, 4 top right, 2 and 1 below
} ZoomOutside;
static ZoomOutside g_zoom_out;

// The front pixel of BG1 |a| and BG2 |b| on a screen with the layers |screen|, in the order of
// mode 1 (BG1 with priority, BG2 with priority, BG1, BG2). |a| and |b| are CGRAM indexes with
// the tile priority in bit 7. The result has bit 7 set when the color math |math| (CGADSUB)
// applies to the pixel.
static uint8 ZoomPic_Pixel(uint8 a, uint8 b, int screen, int math) {
  a = (screen & 1) ? a : 0, b = (screen & 2) ? b : 0;
  int layer = 5;  // the backdrop
  if (a & 0x80 || (a && !(b & 0x80)))
    layer = 0;
  else if (b)
    layer = 1;
  uint8 v = layer == 0 ? a : layer == 1 ? b : 0;
  return (v & 0x7f) | ((math >> layer) & 1) << 7;
}

// Draws the picture from the room's tilemaps and the BG character data in VRAM. |layers| is
// the room's dung_hdr_bg2_properties. The screens are as Dungeon_ResetTorchBackgroundAndPlayer
// sets them and the color math as for a lit room (Dungeon_HandleTranslucencyAndPalette).
static void ZoomPic_Draw(ZoomPic *p, const uint16 *bg1, const uint16 *bg2, int layers) {
  static const int8 kSubScreen[8] = { 0, 1, 1, -1, 1, 1, 1, 1 };
  int tm = 0x16, ts = kSubScreen[layers & 7];
  if (ts < 0)
    tm = 0x17, ts = 0;
  if (layers == 2)
    ts = 3;
  p->math = layers == 7 ? 0x32 : layers == 4 ? 0x62 : layers == 2 ? 0x70 : 0x20;
  Ppu *ppu = g_zenv.ppu;
  const uint16 *maps[2] = { bg1, bg2 };
  uint8 line[2][kZoomPicSide];
  for (int y = 0; y < kZoomPicSide; y++) {
    for (int l = 0; l < 2; l++) {
      const uint16 *row = maps[l] + (y >> 3) * 64;
      uint8 *dst = line[l];
      for (int tx = 0; tx < 64; tx++, dst += 8) {
        uint16 t = row[tx];
        int ta = (ppu->bgLayer[l].tileAdr + (t & 0x3ff) * 16 + ((t & 0x8000) ? 7 - (y & 7) : y & 7)) & 0x7fff;
        uint32 bits = ppu->vram[ta] | ppu->vram[(ta + 8) & 0x7fff] << 16;
        uint8 attr = (t >> 6) & 0xf0;  // the palette * 16 and the priority in bit 7
        for (int i = 0; i < 8; i++) {
          int b = (t & 0x4000) ? i : 7 - i;
          int v = (bits >> b) & 1 | (bits >> (b + 7)) & 2 | (bits >> (b + 14)) & 4 | (bits >> (b + 21)) & 8;
          dst[i] = v ? attr | v : 0;
        }
      }
    }
    uint8 *main = p->main + y * kZoomPicSide, *sub = p->sub + y * kZoomPicSide;
    for (int x = 0; x < kZoomPicSide; x++) {
      uint8 a = (tm & 1) ? line[0][x] : 0, b = (tm & 2) ? line[1][x] : 0;
      main[x] = ZoomPic_Pixel(line[0][x], line[1][x], tm, p->math);
      sub[x] = ZoomPic_Pixel(line[0][x], line[1][x], ts, 0) | ((a | b) & 0x80);
    }
  }
}

// Makes the picture of |room|: from the live tilemaps for the current room, else from the
// room loader on RAM. The BG graphics in VRAM are the current room's, so a room with others
// stays empty.
static void ZoomPic_Build(ZoomPic *p, int room, uint32 key) {
  bool live = room == dungeon_room_index;
  int aux = aux_tile_theme_index;
  if (!live) {
    memcpy(g_zoom_ram_copy, g_ram, sizeof(g_zoom_ram_copy));
    dungeon_room_index = room;
    Dungeon_LoadRoom();
  }
  p->used = true, p->room = room, p->key = key, p->last_use = g_zoom_pic_clock;
  p->empty = dung_want_lights_out || aux_tile_theme_index != aux;
  p->pal = palette_main_indoors;
  if (!p->empty)
    ZoomPic_Draw(p, dung_bg1, dung_bg2, dung_hdr_bg2_properties);
  if (!live)
    memcpy(g_ram, g_zoom_ram_copy, sizeof(g_zoom_ram_copy));
}

static uint32 Zoom_Hash(uint32 h, const void *data, size_t size) {
  const uint8 *d = data;
  for (size_t i = 0; i < size; i++)
    h = (h ^ d[i]) * 16777619;
  return h;
}

// What the picture of |room| comes from: the live tilemaps for the current room, else the
// save game flags of the room and of the rooms next to it (their doors).
static uint32 ZoomPic_Key(int room) {
  uint32 h = Zoom_Hash(2166136261u, &room, sizeof(room));
  if (room == dungeon_room_index) {
    h = Zoom_Hash(h, dung_bg2, 0x2000);
    return Zoom_Hash(h, dung_bg1, 0x2000);
  }
  static const int8 kNext[5] = { 0, -1, 1, -16, 16 };
  for (int i = 0; i < 5; i++) {
    uint16 v = (uint16)(room + kNext[i]) < 0x140 ? save_dung_info[room + kNext[i]] & ~0xf : 0;
    h = Zoom_Hash(h, &v, sizeof(v));
  }
  return h;
}

// The picture of |room|, made (again) when |build| allows it. A picture that is out of date
// still shows until then.
static const ZoomPic *ZoomPic_Get(int room, bool build, int *builds) {
  ZoomPic *p = NULL, *oldest = &g_zoom_pics[0];
  for (int i = 0; i < kZoomPics; i++) {
    ZoomPic *q = &g_zoom_pics[i];
    if (q->used && q->room == room)
      p = q;
    if (!q->used || (oldest->used && q->last_use < oldest->last_use))
      oldest = q;
  }
  uint32 key = ZoomPic_Key(room);
  if ((p == NULL || p->key != key) && build && *builds < 2) {
    ZoomPic_Build(p ? p : oldest, room, key);
    (*builds)++;
    p = p ? p : oldest;
  }
  if (p)
    p->last_use = g_zoom_pic_clock;
  return p && !p->empty && p->pal == palette_main_indoors ? p : NULL;
}

// The colors of |n| pixels of a picture, with its color math, as PpuDrawWholeLine makes them.
static void ZoomPic_Line(const ZoomPic *p, const uint8 *main, const uint8 *sub, uint32 *dst, int n) {
  Ppu *ppu = g_zenv.ppu;
  const uint16 *pal = ppu->cgram;
  uint32 fixed = ppu->fixedColorR | ppu->fixedColorG << 5 | ppu->fixedColorB << 10;
  const uint8 *full = ppu->brightnessMult;
  const uint8 *half = (p->math & 0x40) ? ppu->brightnessMultHalf : full;
  for (int i = 0; i < n; i++) {
    uint32 c = pal[main[i] & 0x7f];
    uint32 r = c & 0x1f, g = (c >> 5) & 0x1f, b = (c >> 10) & 0x1f;
    const uint8 *map = full;
    if (main[i] & 0x80) {
      uint32 c2 = fixed;
      if (sub[i] & 0x7f)
        c2 = pal[sub[i] & 0x7f], map = half;
      uint32 r2 = c2 & 0x1f, g2 = (c2 >> 5) & 0x1f, b2 = (c2 >> 10) & 0x1f;
      if (p->math & 0x80) {
        r = r >= r2 ? r - r2 : 0;
        g = g >= g2 ? g - g2 : 0;
        b = b >= b2 ? b - b2 : 0;
      } else {
        r += r2, g += g2, b += b2;
      }
    }
    dst[i] = map[b] | map[g] << 8 | map[r] << 16;
  }
}

// The rooms around the view, in runs of one quadrant: the colors of |n| pixels to |dst|, or
// (when |dst| is NULL) to |front| whether each pixel covers the sprites (Ppu.outsideFront).
static void Zoom_OutsideRuns(int line, int x, int n, uint32 *dst, uint8 *front) {
  const ZoomOutside *o = &g_zoom_out;
  int wy = o->cam_y + line, wx = o->cam_x + x - o->view_left;
  int ry = (wy >> 9) - o->row + 1;
  while (n > 0) {
    int run = IntMin(256 - (wx & 255), n), rx = (wx >> 9) - o->col + 1;
    const ZoomPic *p = NULL;
    if ((unsigned)ry < 3 && (unsigned)rx < 3 && (o->quads[ry][rx] & (8 >> ((wy >> 7 & 2) | (wx >> 8 & 1)))))
      p = o->pic[ry][rx];
    int ofs = (wy & 511) * kZoomPicSide + (wx & 511);
    if (dst && p) {
      ZoomPic_Line(p, p->main + ofs, p->sub + ofs, dst, run);
    } else if (dst) {
      memset(dst, 0, sizeof(uint32) * run);
    } else {
      for (int i = 0; i < run; i++)
        front[i] = p && (p->sub[ofs + i] & 0x80);
    }
    if (dst)
      dst += run;
    else
      front += run;
    wx += run, n -= run;
  }
}

static void Zoom_FillOutside(int line, int x, int n, uint32 *dst) {
  Zoom_OutsideRuns(line, x, n, dst, NULL);
}

static void Zoom_FrontOutside(int line, int x, int n, uint8 *front) {
  Zoom_OutsideRuns(line, x, n, NULL, front);
}

// The iris (at a door, after a fall, when Link dies) is a window from an HDMA table: 224
// lines of 8-bit positions around Link. A zoomed frame has more lines and is wider. So the
// PPU draws the same shape itself, over the whole frame (its iris fields): bigger by the
// frame's size, so it covers the frame as the table covers the SNES screen and closes in the
// same time. Indoors, and when Link dies. At a door outdoors the frame shows only the SNES
// screen while the iris runs, and the table does.
void Zoom_ConfigureIris(bool zoom) {
  Ppu *ppu = g_zenv.ppu;
  int x, y, radius;
  ppu->irisOn = zoom && (player_is_indoors || main_module_index == 18) &&
                IrisSpotlight_Shape(&x, &y, &radius);
  if (!ppu->irisOn)
    return;
  ppu->irisX = x, ppu->irisY = y;
  ppu->irisRadiusX = 2 * radius * (256 + 2 * g_zoom.side) / 256;
  ppu->irisRadiusY = radius * (224 + g_zoom.top + g_zoom.bottom) / 224;
}

void Zoom_ConfigureOutside(bool zoom) {
  Ppu *ppu = g_zenv.ppu;
  ppu->outsideFill = NULL;
  ppu->outsideFront = NULL;
  int room = dungeon_room_index;
  // Not during a blank screen, and not during a window from an HDMA table that the PPU does
  // not draw over the whole frame.
  if (!zoom || !g_zoom_room.on || !Zoom_CanShowAround() || ppu->forcedBlank ||
      (W12SEL_copy == 0x33 && (HDMAEN_copy & 0x80) && !ppu->irisOn))
    return;
  ZoomOutside *o = &g_zoom_out;
  g_zoom_pic_clock++;
  o->col = room & 15, o->row = room >> 4;
  // The PPU's BG2 scroll (with a shake) in the game's dungeon coordinates.
  o->cam_x = BG2HOFS_copy2 + ((int16)((ppu->bgLayer[1].hScroll - BG2HOFS_copy2) << 6) >> 6);
  o->cam_y = BG2VOFS_copy2 + ((int16)((ppu->bgLayer[1].vScroll - BG2VOFS_copy2) << 6) >> 6);
  o->view_left = ppu->extraLeftRight + ppu->frameShiftX;
  const uint8 *floor = GetDungmapFloorRooms();
  // New pictures need the room's BG graphics in VRAM, so only while the room runs, or shows
  // in an iris.
  bool build = ppu->irisOn || (main_module_index == 7 &&
               (submodule_index == 0 || (Zoom_InSeamDoor() && subsubmodule_index >= 2)));
  int builds = 0;
  for (int i = 0; i < 9; i++) {
    int c = o->col + i % 3 - 1, r = o->row + i / 3 - 1, n = r * 16 + c;
    o->pic[i / 3][i % 3] = NULL;
    int quads = (c < 0 || c > 15 || r < 0 || r > 15) ? 0 : Zoom_SeenQuadrants(n, floor);
    o->quads[i / 3][i % 3] = quads;
    if (quads)
      o->pic[i / 3][i % 3] = ZoomPic_Get(n, build, &builds);
  }
  ppu->outsideFill = Zoom_FillOutside;
  ppu->outsideFront = Zoom_FrontOutside;
}

// Whether the frame shows room |to| from room |from| and the other way round, so a door
// between them can change rooms with no scroll: lit rooms of one dungeon floor, with the same
// BG graphics and palette (Zoom_QuadrantShows, ZoomPic_Get). Called when the game has the
// new room's number and still the old room's data.
bool Zoom_RoomsShowEachOther(int from, int to) {
  if (!Zoom_Active() || !g_config.new_renderer || g_zenv.ppu->mode != 1 || !Zoom_CanShowAround() ||
      dung_want_lights_out_copy)
    return false;
  if (from == to)
    return true;
  const uint8 *floor = GetDungmapFloorRooms(), *hdr = GetRoomHeaderPtr(to);
  return Zoom_OnFloor(floor, from) && Zoom_OnFloor(floor, to) && !(hdr[0] & 1) &&
         hdr[2] == aux_tile_theme_index && GetDungPalInfo(hdr[1])->pal0 == palette_main_indoors;
}

void Zoom_SetScreenOrigin(int x, int y) {
  g_zoom_origin[0] = x, g_zoom_origin[1] = y;
}

void Zoom_ScreenOrigin(int *x, int *y) {
  *x = g_zoom_origin[0], *y = g_zoom_origin[1];
}

void Zoom_OnStateLoaded(void) {
  g_zoom_room.on = false;
  for (int i = 0; i < kZoomPics; i++)
    g_zoom_pics[i].used = false;
}

// The position of each OAM entry this frame. mode as in Ppu.objPosMode; x8 and y8 are the OAM
// bytes that went with it, to see if other code wrote the entry later.
typedef struct ZoomOamPos {
  int16 x, y;
  uint8 x8, y8, mode;
} ZoomOamPos;
static ZoomOamPos g_zoom_oam[128];
static uint8 g_zoom_oam_before[0x200];
static bool g_zoom_oam_saved;

void ZoomOam_Clear(void) {
  memset(g_zoom_oam, 0, sizeof(g_zoom_oam));
}

void ZoomOam_Set(OamEnt *oam, uint16 x, uint16 y) {
  unsigned i = oam - oam_buf;
  if (i >= 128)
    return;
  ZoomOamPos *p = &g_zoom_oam[i];
  // Some code hides an entry with y 0xf0, below the SNES screen. That is in a zoomed view.
  p->x = x, p->y = y, p->x8 = oam->x, p->y8 = oam->y, p->mode = (y == 0xf0) ? 0 : 1;
}

void ZoomOam_Text(OamEnt *oam, int count) {
  for (unsigned i = oam - oam_buf; count-- > 0 && i < 128; i++) {
    ZoomOamPos *p = &g_zoom_oam[i];
    p->x = p->y = 0, p->x8 = oam_buf[i].x, p->y8 = oam_buf[i].y, p->mode = 3;
  }
}

void ZoomOam_Near(int first, int count, int x, int y) {
  for (int i = first; i < first + count && i < 128; i++) {
    ZoomOamPos *p = &g_zoom_oam[i];
    if (p->mode != 1)
      p->x = x, p->y = y, p->x8 = oam_buf[i].x, p->y8 = oam_buf[i].y, p->mode = 2;
  }
}

void ZoomOam_BeforeObject(void) {
  g_zoom_oam_saved = Zoom_Active();
  if (g_zoom_oam_saved)
    memcpy(g_zoom_oam_before, oam_buf, sizeof(g_zoom_oam_before));
}

void ZoomOam_AfterObject(int x, int y) {
  if (!g_zoom_oam_saved)
    return;
  g_zoom_oam_saved = false;
  const uint32 *now = (const uint32 *)oam_buf, *before = (const uint32 *)g_zoom_oam_before;
  for (int i = 0; i < 128; i++) {
    ZoomOamPos *p = &g_zoom_oam[i];
    if (now[i] != before[i] && !(p->mode == 1 && p->x8 == oam_buf[i].x && p->y8 == oam_buf[i].y))
      p->x = x, p->y = y, p->x8 = oam_buf[i].x, p->y8 = oam_buf[i].y, p->mode = 2;
  }
}

void ZoomOam_CopyToPpu(void) {
  Ppu *ppu = g_zenv.ppu;
  if (!(enhanced_features1 & kFeatures1_ZoomOut))
    return;
  for (int i = 0; i < 128; i++) {
    ZoomOamPos *p = &g_zoom_oam[i];
    // Other code wrote the entry after the position was set: use the OAM bytes.
    bool same = oam_buf[i].x == p->x8 && oam_buf[i].y == p->y8;
    ppu->objPosMode[i] = same ? p->mode : 0;
    ppu->objPosX[i] = p->x;
    ppu->objPosY[i] = p->y;
  }
}
