// Modern mode: the detailed dungeon map (M-8 in docs/modern-tracker.md, key DetailedMap).
// X in a dungeon opens it in place of the game's dungeon map. It keeps the classic map's look and
// its rules: blue rooms on a dark grid, one floor at a time, the parts of rooms that Link has been
// in, with the dungeon's map also the other parts (darker), and with the compass the boss. Each
// room is drawn from its real floor plan: the tile attributes that the game's room loader makes,
// on a copy of RAM. So a floor fills the screen at 4 times the SNES resolution. A small floor
// list at the top left chooses the floor. L and R zoom in until one room fills the space, and the
// d-pad then scrolls. The game holds still while the map is open (A5).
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
#include "dungeon.h"
#include "misc.h"
#include "hud.h"
#include "messaging.h"
#include "secrets.h"
#include "modern_slot.h"

enum {
  kDdm_Cells = 64,        // floor plan cells per room side, 8 pixels each
  kDdm_Rooms = 0x100,     // the rooms that dungeon maps show
  kDdm_MaxFloors = 8,
  kDdm_ListWidth = 220,   // the floor list's column, at the left of the map space
  kDdm_ListRow = 46,
  kDdm_BoxX = 30,         // the floor boxes in the column
  kDdm_BoxWidth = 84,
  kDdm_BoxHeight = 40,
  kDdm_Margin = 14,       // between the floor's frame and its grid
  kDdm_NoFloor = -1,
  kDdm_Cells25 = 25,      // the cells of a floor's grid, 5 by 5
  kDdm_PicBudget = 32 << 20,  // bytes for room pictures; the least recently shown go first
  kDdm_SharpenPixels = 400000,  // room picture pixels made at the new size per frame, once the zoom stops
};
static const uint32 kDdm_Clear = 0xff000000;  // a room picture's pixel that shows what is below

// The classic map's colors.
enum {
  kDdm_Room = 0x397be7,       // a room's floor
  kDdm_Grid = 0x393939,
  kDdm_Label = 0xadadff,      // the floor names and the frame of the floor
  kDdm_FrameDark = 0x00396b,
  kDdm_Gold = 0xf8d040,
};

// What a cell of a floor plan shows. Raised: a block, a statue, a crystal peg that is up, or a
// small piece of wall that stands free in the room (furniture, a pillar).
enum {
  kCell_Wall, kCell_Floor, kCell_Pit, kCell_Water, kCell_Stairs, kCell_Door, kCell_Shallow, kCell_Ice,
  kCell_Spikes, kCell_Ledge, kCell_ConveyorUp, kCell_ConveyorDown, kCell_ConveyorLeft, kCell_ConveyorRight,
  kCell_Raised, kCell_SpikeBlock, kCells,
};
// In DdmPlan.cell: a slope, cut on the diagonal, with the tile's flips in bits 4 and 5 and the
// kind of its solid half in the low bits.
enum { kCell_Slope = 0x80 };
enum { kLook_MapOnly = 0x10 };  // a part of a room that Link has not been in: only the map shows it

// The colors of each kind of cell, in a part that Link has been in and in a part that only the
// map shows. Doors are yellow, as the classic map marks them.
static const uint32 kDdm_Colors[2][kCells] = {
  { 0x000000, kDdm_Room, 0x0a1230, 0x2452b8, 0x9cc8ff, 0xf0c848, 0x2c66cc, 0x9ccdf8,
    kDdm_Room, 0x2a5ec4, kDdm_Room, kDdm_Room, kDdm_Room, kDdm_Room, 0x7cb4ff, 0x2a3660 },
  { 0x000000, 0x2a3c62, 0x080c18, 0x1c2a4c, 0x4a6490, 0x6c6038, 0x22345a, 0x4f6688,
    0x2a3c62, 0x22345a, 0x2a3c62, 0x2a3c62, 0x2a3c62, 0x2a3c62, 0x41587f, 0x1a2036 },
};
static const uint32 kDdm_Edge[2] = { 0x1a4498, 0x18233a };     // along walls, and spike dots
static const uint32 kDdm_Pattern[2] = { 0x2a5ec4, 0x22345a };  // the arrows on conveyors
static const uint32 kDdm_Line[2] = { 0x163a8a, 0x141c30 };     // around raised cells and things
static const uint32 kDdm_PotFill[2] = { 0x9cc8ff, 0x4a6490 };
static const uint32 kDdm_Flame[2] = { 0xf0a040, 0x6c5030 };

// Things drawn on top of the floor, one per object: pots (and other things to lift), torches and
// crystal pegs that are down.
enum { kThing_Pot, kThing_Torch, kThing_PegDown };
enum { kDdm_MaxThings = 128 };
typedef struct DdmThing {
  uint8 type, x0, y0, x1, y1;  // cells, the last ones included
} DdmThing;

static const char *const kDdm_SkullPic[] = {
  "..KKKKK..", ".KWWWWWK.", "KWWWWWWWK", "KWKKWKKWK", "KWKKWKKWK", "KWWWKWWWK", ".KWWWWWK.",
  "..KWKWK..", "...KKK...", NULL };

typedef struct DdmPlan {
  bool built, two_layers;
  uint32 key;
  // The tile attributes of BG2 and BG1, as Dungeon_LoadAttributeTable makes them.
  uint8 attr[2][kDdm_Cells * kDdm_Cells];
  uint8 cell[kDdm_Cells * kDdm_Cells];  // what each cell shows (kCell_*), both layers together
  int nthings;
  DdmThing things[kDdm_MaxThings];
} DdmPlan;

typedef struct DdmArea {
  int n, x0, y0, x1, y1;  // a number of cells and their bounds
} DdmArea;

// A room of the shown floor as a picture, |size| pixels per side (0: none). Walls are kDdm_Clear.
typedef struct DdmRoomPic {
  uint32 *px;
  int size, bytes;
  uint32 shown;  // g_ddm_clock when last drawn
} DdmRoomPic;

typedef struct DdmState {
  int dung, below, above;           // the dungeon, its floors below 1F and from 1F up
  int c0, c1, r0, r1;               // the columns and rows of the grid that any floor uses
  uint8 room[kDdm_MaxFloors][25];   // the room in each cell (0x0f: none), floor 0 the lowest
  uint8 quads[kDdm_MaxFloors][25];  // the quadrants of the room that the map draws
  int8 floor_of[kDdm_Rooms];        // the floor of each room on this map, or kDdm_NoFloor
  uint8 cell_of[kDdm_Rooms];
  int floor;                        // the floor shown
  int link_floor, link_cell;        // Link's place on this map, or -1
  // The view. Floor units: 512 per room (a room's pixels), from the grid's top left.
  int step;                         // the zoom step, 0 the whole floor
  float size;                       // pixels per room now: it glides to the step's size
  float cx, cy;                     // the view center that the player wants, in floor units
  int hold;                         // frames that the d-pad is held
  int space_w, space_h;             // the most that the floor's frame can take, from the last draw
  DdmRoomPic pics[kDdm_Cells25];    // the shown floor's rooms
  int pics_floor, pic_bytes;
} DdmState;

static DdmPlan g_ddm_plans[kDdm_Rooms];
static uint8 g_ddm_ram[0x20000];
static int16 g_ddm_list[kDdm_Cells * kDdm_Cells];
static DdmState g_ddm;
static uint32 g_ddm_clock;

static int Ddm_Floors(void) {
  return g_ddm.below + g_ddm.above;
}

static void Ddm_FloorName(int floor, char *name, size_t size) {
  int f = floor - g_ddm.below;
  if (f >= 0)
    snprintf(name, size, "%dF", f + 1);
  else
    snprintf(name, size, "B%d", -f);
}

static bool Ddm_HasMap(void) {
  return (link_dungeon_map & kUpperBitmasks[g_ddm.dung]) != 0;
}

// ---- Floor plans

// What a cell of one layer shows, from its tile attribute (as tile_detect.c names them). Indoors
// 0x04 is a wall too.
static int Ddm_Kind(uint8 a) {
  if ((a >= 0x01 && a <= 0x04) || a == 0x26 || a == 0x43 || (a >= 0x6c && a <= 0x6f) ||
      (a >= 0x18 && a <= 0x1b))
    return kCell_Wall;
  if (a >= 0x10 && a <= 0x13)
    return kCell_Slope | (a & 3) << 4 | kCell_Wall;
  if (a == 0x20 || (a >= 0xb0 && a <= 0xbd))
    return kCell_Pit;
  if (a == 0x08)
    return kCell_Water;
  if (a == 0x09)
    return kCell_Shallow;
  if (a == 0x0d)
    return kCell_Spikes;
  if (a == 0x0e || a == 0x0f)
    return kCell_Ice;
  if (a >= 0x28 && a <= 0x2f)
    return kCell_Ledge;
  if (a >= 0x68 && a <= 0x6b)
    return kCell_ConveyorUp + (a - 0x68);
  if (a == 0x27 || a == 0x67)  // blocks and statues (what the hookshot grabs), crystal pegs up
    return kCell_Raised;
  if (a == 0x44)
    return kCell_SpikeBlock;
  if ((a >= 0x1d && a <= 0x1f) || a == 0x22 || (a >= 0x30 && a <= 0x39) || (a >= 0x3d && a <= 0x3f) ||
      a == 0x5e || a == 0x5f)
    return kCell_Stairs;
  if ((a >= 0x80 && a <= 0xaf) || a >= 0xf0)
    return kCell_Door;
  return kCell_Floor;  // also chests: the map does not give away what is not found yet
}

static int Ddm_ThingType(uint8 a) {
  if ((a >= 0x70 && a <= 0x7f) || (a >= 0x50 && a <= 0x56))
    return kThing_Pot;
  if (a >= 0xc0 && a <= 0xcf)
    return kThing_Torch;
  if (a == 0x66)
    return kThing_PegDown;
  return -1;
}

static bool Ddm_Solid(int cell) {
  return (cell & 0xf) == kCell_Wall;
}

// The kind of cell at pixel (x, y) of the room.
static int Ddm_KindAt(const DdmPlan *p, int x, int y) {
  int c = p->cell[(y >> 3) * kDdm_Cells + (x >> 3)];
  if (c & kCell_Slope) {
    int fx = (c & 0x10) ? 7 - (x & 7) : x & 7, fy = (c & 0x20) ? 7 - (y & 7) : y & 7;
    return fx + fy < 7 ? c & 0xf : kCell_Floor;
  }
  return c;
}

// BG1 is a level of its own when its attributes are not all the same: a plain floor or an empty
// layer has one attribute everywhere.
static bool Ddm_TwoLayers(const uint8 *bg1) {
  for (int i = 1; i < kDdm_Cells * kDdm_Cells; i++)
    if (bg1[i] != bg1[0])
      return true;
  return false;
}

// Marks in |done| the cells joined to |start| (side by side) that have its |key|, lists them in
// g_ddm_list and returns their bounds.
static DdmArea Ddm_Flood(const uint8 *key, uint8 *done, int start) {
  static const int8 kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
  DdmArea a = { 0, kDdm_Cells, kDdm_Cells, -1, -1 };
  int end = 0;
  g_ddm_list[end++] = start, done[start] = 1;
  while (a.n < end) {
    int i = g_ddm_list[a.n++], x = i % kDdm_Cells, y = i / kDdm_Cells;
    a.x0 = IntMin(a.x0, x), a.x1 = IntMax(a.x1, x), a.y0 = IntMin(a.y0, y), a.y1 = IntMax(a.y1, y);
    for (int d = 0; d < 4; d++) {
      int nx = x + kDx[d], ny = y + kDy[d], j = ny * kDdm_Cells + nx;
      if ((unsigned)nx < kDdm_Cells && (unsigned)ny < kDdm_Cells && !done[j] && key[j] == key[start])
        done[j] = 1, g_ddm_list[end++] = j;
    }
  }
  return a;
}

// A thing per object. A group of objects side by side with even sides is split into 2x2 cells
// each, the size of most of them.
static void Ddm_AddThing(DdmPlan *p, int type, DdmArea a) {
  int w = a.x1 - a.x0 + 1, h = a.y1 - a.y0 + 1, unit = (w % 2 == 0 && h % 2 == 0);
  int step_x = unit ? 2 : w, step_y = unit ? 2 : h;
  for (int y = a.y0; y <= a.y1; y += step_y)
    for (int x = a.x0; x <= a.x1; x += step_x)
      if (p->nthings < kDdm_MaxThings)
        p->things[p->nthings++] = (DdmThing){ type, x, y, x + step_x - 1, y + step_y - 1 };
}

// What each cell shows, from both layers, and the things on the floor.
static void Ddm_MakeCells(DdmPlan *p) {
  enum { kN = kDdm_Cells * kDdm_Cells };
  uint8 *c = p->cell, key[kN], done[kN];
  for (int i = 0; i < kN; i++) {
    int k0 = Ddm_Kind(p->attr[0][i]), k1 = p->two_layers ? Ddm_Kind(p->attr[1][i]) : kCell_Floor;
    // A wall on either layer is a wall; else the more telling kind of the two (a door, stairs, a
    // pit or water over plain floor).
    c[i] = Ddm_Solid(k0) ? k0 : Ddm_Solid(k1) ? k1 : k0 == kCell_Floor ? k1 : k0;
  }
  // A ledge between two walls is part of a wall's rim, not a step in the floor.
  for (int i = 0; i < kN; i++) {
    int x = i % kDdm_Cells, y = i / kDdm_Cells;
    if (c[i] != kCell_Ledge || x == 0 || y == 0 || x == kDdm_Cells - 1 || y == kDdm_Cells - 1)
      continue;
    if ((Ddm_Solid(c[i - 1]) && Ddm_Solid(c[i + 1])) ||
        (Ddm_Solid(c[i - kDdm_Cells]) && Ddm_Solid(c[i + kDdm_Cells])))
      c[i] = kCell_Wall;
  }
  // A small piece of wall that touches no other wall and not the room's edge stands free in the
  // room: furniture or a pillar. It shows raised.
  for (int i = 0; i < kN; i++)
    key[i] = Ddm_Solid(c[i]);
  memset(done, 0, sizeof(done));
  for (int i = 0; i < kN; i++) {
    if (!key[i] || done[i])
      continue;
    DdmArea a = Ddm_Flood(key, done, i);
    if (a.x0 == 0 || a.y0 == 0 || a.x1 == kDdm_Cells - 1 || a.y1 == kDdm_Cells - 1 ||
        a.x1 - a.x0 >= 8 || a.y1 - a.y0 >= 8)
      continue;
    for (int j = 0; j < a.n; j++)
      c[g_ddm_list[j]] = (c[g_ddm_list[j]] & ~0xf) | kCell_Raised;
  }
  p->nthings = 0;
  for (int layer = 0; layer < 1 + p->two_layers; layer++) {
    const uint8 *attr = p->attr[layer];
    for (int i = 0; i < kN; i++)
      key[i] = Ddm_ThingType(attr[i]) >= 0 ? attr[i] : 0;
    memset(done, 0, sizeof(done));
    for (int i = 0; i < kN; i++)
      if (key[i] && !done[i])
        Ddm_AddThing(p, Ddm_ThingType(attr[i]), Ddm_Flood(key, done, i));
  }
}

// Changes when the room would load differently: its doors, chests and walls opened, and the
// crystal pegs.
static uint32 Ddm_PlanKey(int room) {
  return (save_dung_info[room] >> 4) | (uint32)orange_blue_barrier_state << 12;
}

// The tile attributes of |room|: live for Link's room, else from the game's room loader run on
// a copy of RAM.
static void Ddm_BuildPlan(int room) {
  DdmPlan *p = &g_ddm_plans[room];
  if (room == dungeon_room_index && main_module_index == 7) {
    memcpy(p->attr[0], dung_bg2_attr_table, sizeof(p->attr[0]));
    memcpy(p->attr[1], dung_bg1_attr_table, sizeof(p->attr[1]));
    p->two_layers = Ddm_TwoLayers(p->attr[1]);
    Ddm_MakeCells(p);
    p->built = false;  // it changes while Link is in it
    return;
  }
  uint32 key = Ddm_PlanKey(room);
  if (p->built && p->key == key)
    return;
  memcpy(g_ddm_ram, g_ram, sizeof(g_ddm_ram));
  Init_LoadDefaultTileAttr();
  dungeon_room_index = room;
  Dungeon_LoadRoom();
  Dungeon_LoadCustomTileAttr();
  Dungeon_LoadAttributeTable();
  memcpy(p->attr[0], dung_bg2_attr_table, sizeof(p->attr[0]));
  memcpy(p->attr[1], dung_bg1_attr_table, sizeof(p->attr[1]));
  memcpy(g_ram, g_ddm_ram, sizeof(g_ddm_ram));
  p->two_layers = Ddm_TwoLayers(p->attr[1]);
  Ddm_MakeCells(p);
  p->built = true, p->key = key;
}

// The dungeon's floors and rooms from the map's floor layouts, their plans, and Link's place.
static void Ddm_Setup(int dung) {
  DdmState *s = &g_ddm;
  s->dung = dung;
  DungeonMap_GetFloors(dung, &s->below, &s->above);
  if (s->below + s->above > kDdm_MaxFloors)
    s->above = kDdm_MaxFloors - s->below;
  MemBlk layout = kDungMap_FloorLayout(dung);
  memset(s->floor_of, kDdm_NoFloor, sizeof(s->floor_of));
  s->c0 = s->r0 = 4, s->c1 = s->r1 = 0;
  for (int f = 0; f < Ddm_Floors(); f++) {
    for (int c = 0; c < 25; c++) {
      int i = f * 25 + c;
      uint8 room = i < (int)layout.size ? layout.ptr[i] : 0x0f;
      s->room[f][c] = room;
      s->quads[f][c] = room != 0x0f ? DungeonMap_RoomQuadrants(dung, f, c) : 0;
      if (room == 0x0f)
        continue;
      s->c0 = IntMin(s->c0, c % 5), s->c1 = IntMax(s->c1, c % 5);
      s->r0 = IntMin(s->r0, c / 5), s->r1 = IntMax(s->r1, c / 5);
      if (s->floor_of[room] == kDdm_NoFloor)
        s->floor_of[room] = f, s->cell_of[room] = c;
      Ddm_BuildPlan(room);
    }
  }
  if (s->c0 > s->c1)
    s->c0 = s->r0 = 0, s->c1 = s->r1 = 4;
  s->link_floor = s->link_cell = -1;
  if (main_module_index == 7 && (cur_palace_index_x2 >> 1) == dung) {
    int f = s->below + (int8)dung_cur_floor, room = DungeonMap_RoomOnMap(dungeon_room_index);
    for (int c = 0; c < 25 && f >= 0 && f < Ddm_Floors(); c++) {
      if (s->room[f][c] == room)
        s->link_floor = f, s->link_cell = c;
    }
  }
  s->step = ModernSlot_MapZoom(kMapZoom_Dungeon), s->size = 0, s->hold = 0, s->space_w = s->space_h = 0;
  s->cx = (s->c1 - s->c0 + 1) * 256.0f, s->cy = (s->r1 - s->r0 + 1) * 256.0f;
  s->pics_floor = -1;
}

void DetailedDungeonMap_StartView(void) {
  Ddm_Setup(cur_palace_index_x2 >> 1);
  g_ddm.floor = g_ddm.link_floor >= 0 ? g_ddm.link_floor : g_ddm.below;
}

void DetailedDungeonMap_Open(void) {
  detailmap_state = kDetailedMap_Dungeon;
  DetailedDungeonMap_StartView();
  sound_effect_2 = kDmap_Sfx;
}

// ---- The view

static int Ddm_Cols(void) {
  return g_ddm.c1 - g_ddm.c0 + 1;
}

static int Ddm_Rows(void) {
  return g_ddm.r1 - g_ddm.r0 + 1;
}

// Pixels per room at zoom step |step|: the whole floor at 0, then 1.5 times bigger per step, up
// to one room that fills the space. 0 before the first draw.
static int Ddm_StepSize(int step) {
  const DdmState *s = &g_ddm;
  if (!s->space_w)
    return 0;
  int fit = IntMin((s->space_w - 2 * kDdm_Margin) / Ddm_Cols(), (s->space_h - 2 * kDdm_Margin) / Ddm_Rows());
  int most = IntMax(fit, IntMin(s->space_w, s->space_h) - 2 * kDdm_Margin);
  float size = fit;
  for (int i = 0; i < step; i++)
    size = fminf(size * 1.5f, most);
  return (int)size;
}

static int Ddm_MaxStep(void) {
  int n = 0;
  while (n < 8 && Ddm_StepSize(n + 1) > Ddm_StepSize(n))
    n++;
  return n;
}

// The floor's frame at |size| pixels per room: around the grid, at most the whole space.
static void Ddm_FrameSize(int size, int *fw, int *fh) {
  *fw = IntMin(size * Ddm_Cols() + 2 * kDdm_Margin, g_ddm.space_w);
  *fh = IntMin(size * Ddm_Rows() + 2 * kDdm_Margin, g_ddm.space_h);
}

// A view center on one axis that keeps the grid of |n| rooms and its margin over the whole
// frame, |frame| pixels long. A grid that fits shows in the middle.
static float Ddm_ClampAxis(float c, int n, int size, int frame) {
  float half = frame * 256.0f / size, margin = kDdm_Margin * 512.0f / size, len = n * 512.0f;
  if (len + 2 * margin <= 2 * half + 1)
    return len / 2;
  return c < half - margin ? half - margin : c > len + margin - half ? len + margin - half : c;
}

static void Ddm_ClampView(int size, float *cx, float *cy) {
  int fw, fh;
  Ddm_FrameSize(size, &fw, &fh);
  *cx = Ddm_ClampAxis(*cx, Ddm_Cols(), size, fw);
  *cy = Ddm_ClampAxis(*cy, Ddm_Rows(), size, fh);
}

// After a floor change while zoomed in: when the view would show the middle of no part of a room
// that the map shows, it moves to the middle of those parts.
static void Ddm_ViewSomeRoom(void) {
  DdmState *s = &g_ddm;
  int size = Ddm_StepSize(s->step), fw, fh, x0 = 1 << 12, y0 = 1 << 12, x1 = -1, y1 = -1;
  Ddm_FrameSize(size, &fw, &fh);
  float vx = s->cx, vy = s->cy, hw = fw * 256.0f / size, hh = fh * 256.0f / size;
  Ddm_ClampView(size, &vx, &vy);
  for (int cell = 0; cell < kDdm_Cells25; cell++) {
    int room = s->room[s->floor][cell], c = cell % 5 - s->c0, r = cell / 5 - s->r0;
    if (room == 0x0f || c < 0 || r < 0)
      continue;
    int shown = s->quads[s->floor][cell] & (Ddm_HasMap() ? 0xf : save_dung_info[room] & 0xf);
    for (int q = 0; q < 4; q++) {
      if (!(shown & 8 >> q))
        continue;
      int x = c * 512 + (q & 1) * 256, y = r * 512 + (q >> 1) * 256;
      if (fabsf(x + 128 - vx) < hw && fabsf(y + 128 - vy) < hh)
        return;
      x0 = IntMin(x0, x), x1 = IntMax(x1, x + 256), y0 = IntMin(y0, y), y1 = IntMax(y1, y + 256);
    }
  }
  if (x1 >= 0)
    s->cx = (x0 + x1) * 0.5f, s->cy = (y0 + y1) * 0.5f;
}

// Centers the view on Link, when he is on the shown floor.
static void Ddm_ViewLink(void) {
  DdmState *s = &g_ddm;
  if (s->link_floor != s->floor)
    return;
  s->cx = (s->link_cell % 5 - s->c0) * 512 + (link_x_coord & 0x1ff) + 8;
  s->cy = (s->link_cell / 5 - s->r0) * 512 + (link_y_coord & 0x1ff) + 12;
}

void DetailedDungeonMap_Input(int zoom_key) {
  DdmState *s = &g_ddm;
  g_ddm_clock++;
  if (DidPressButtonForMap() || (filtered_joypad_H & kJoypadH_B)) {
    detailmap_state = 0;
    sound_effect_2 = kDmap_Sfx;
    return;
  }
  // Floors: up and down on the whole floor. Zoomed in, the d-pad scrolls, and the world map's
  // other button (Select, or X when Select is the map button) goes a floor up, then round.
  int f = s->floor;
  bool other = Hud_XHoldsItem() ? (filtered_joypad_L & kJoypadL_X) : (filtered_joypad_H & kJoypadH_Select);
  if (s->step == 0 && filtered_joypad_H & kJoypadH_Up && f < Ddm_Floors() - 1)
    f++;
  if (s->step == 0 && filtered_joypad_H & kJoypadH_Down && f > 0)
    f--;
  if (other && Ddm_Floors() > 1)
    f = (f + 1) % Ddm_Floors();
  bool to_link = filtered_joypad_H & kJoypadH_Y && s->link_floor >= 0;
  if (to_link)
    f = s->link_floor;
  if (!s->space_w) {  // before the first draw
    s->floor = f;
    return;
  }
  if (f != s->floor) {
    s->floor = f, sound_effect_2 = kDmap_Tick;
    if (s->step > 0)
      Ddm_ViewSomeRoom();
  }
  if (to_link)
    Ddm_ViewLink();
  int step = s->step;
  if ((filtered_joypad_L & kJoypadL_R || zoom_key > 0) && s->step < Ddm_MaxStep()) {
    if (s->step == 0)  // the whole floor has no center of its own: zoom in on Link
      Ddm_ViewLink();
    s->step++, sound_effect_2 = 32;
  }
  if ((filtered_joypad_L & kJoypadL_L || zoom_key < 0) && s->step > 0)
    s->step--, sound_effect_2 = 32;
  if (s->step != step)
    ModernSlot_SetMapZoom(kMapZoom_Dungeon, s->step);
  // The zoom glides to its step, in equal ratios per frame.
  int target = Ddm_StepSize(s->step);
  s->size = s->size <= 0 ? target : expf(logf(s->size) + (logf(target) - logf(s->size)) * 0.3f);
  if (fabsf(s->size / target - 1) < 0.01f)
    s->size = target;
  // The d-pad scrolls, faster while held, from the view as it will show: a scroll against an
  // edge does not build up.
  uint8 dirs = s->step > 0 ? joypad1H_last & kJoypadH_AnyDir : 0;
  s->hold = dirs ? s->hold + 1 : 0;
  if (dirs) {
    float speed = (8 + IntMin(s->hold, 40) * 0.5f) * 512 / s->size;
    Ddm_ClampView(target, &s->cx, &s->cy);
    if (dirs & kJoypadH_Left) s->cx -= speed;
    if (dirs & kJoypadH_Right) s->cx += speed;
    if (dirs & kJoypadH_Up) s->cy -= speed;
    if (dirs & kJoypadH_Down) s->cy += speed;
  }
}

// ---- The floor's picture

// What pixel (x, y) of a room shows: a kind of cell, with kLook_MapOnly in a part that Link has
// not been in. A wall where the map shows nothing: outside the room's quadrants on the map, and
// in parts that Link has not been in without the dungeon's map.
static int Ddm_Look(const DdmPlan *p, int quads, int seen, bool map, int x, int y) {
  if ((unsigned)x >= 512 || (unsigned)y >= 512)
    return kCell_Wall;
  int bit = 8 >> ((y >> 8) * 2 + (x >> 8));
  if (!(quads & bit) || !((seen & bit) || map))
    return kCell_Wall;
  int k = Ddm_KindAt(p, x, y);
  return k == kCell_Wall || (seen & bit) ? k : k | kLook_MapOnly;
}

// A door cell shows as a door only near open ground (within two cells along a line). The middle of
// a long run of door cells (a passage between two quadrants) shows as floor.
static bool Ddm_DoorEnd(const DdmPlan *p, int quads, int seen, bool map, int x, int y) {
  static const int8 kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
  for (int d = 0; d < 4; d++)
    for (int n = 8; n <= 16; n += 8) {
      int k = Ddm_Look(p, quads, seen, map, x + kDx[d] * n, y + kDy[d] * n) & 0xf;
      if (k != kCell_Wall && k != kCell_Door)
        return true;
    }
  return false;
}

// The patterns of floor kinds at room pixel (x, y): dots on spikes, arrows on conveyors.
static bool Ddm_PatternAt(int kind, int x, int y) {
  if (kind == kCell_Spikes)
    return (x & 7) >= 2 && (x & 7) < 6 && (y & 7) >= 2 && (y & 7) < 6;
  if (kind < kCell_ConveyorUp || kind > kCell_ConveyorRight)
    return false;
  int across = kind <= kCell_ConveyorDown ? x : y, along = kind <= kCell_ConveyorDown ? y : x;
  int forward = kind == kCell_ConveyorUp || kind == kCell_ConveyorLeft ? along : -along;
  return ((forward + abs((across & 15) - 8)) & 15) < 5;
}

// The things on a room's floor, where the map shows the room.
static void Ddm_DrawThings(DmapCanvas *cv, int x0, int y0, int size, const DdmPlan *p, int quads,
                           int seen, bool map) {
  int t = size >= 400 ? 2 : 1;
  for (int i = 0; i < p->nthings; i++) {
    const DdmThing *th = &p->things[i];
    int rx0 = th->x0 * 8, ry0 = th->y0 * 8, rx1 = (th->x1 + 1) * 8, ry1 = (th->y1 + 1) * 8;
    int look = Ddm_Look(p, quads, seen, map, (rx0 + rx1) / 2, (ry0 + ry1) / 2);
    if ((look & 0xf) == kCell_Wall)
      continue;
    int dim = look >> 4;
    float k = size / 512.0f, cx = x0 + (rx0 + rx1) * 0.5f * k, cy = y0 + (ry0 + ry1) * 0.5f * k;
    float r = IntMin(rx1 - rx0, ry1 - ry0) * 0.5f * k;
    if (th->type == kThing_Pot) {
      Dmap_Disc(cv, cx, cy, r, kDdm_Line[dim], 256);
      Dmap_Disc(cv, cx, cy, r - t, kDdm_PotFill[dim], 256);
      if (r >= 4)
        Dmap_Disc(cv, cx, cy, r * 0.3f, kDdm_Line[dim], 256);
    } else if (th->type == kThing_Torch) {
      Dmap_Disc(cv, cx, cy, r, kDdm_Line[dim], 256);
      Dmap_Disc(cv, cx, cy, r * 0.5f, kDdm_Flame[dim], 256);
    } else {
      int px0 = x0 + (int)(rx0 * k), py0 = y0 + (int)(ry0 * k);
      int w = x0 + (int)(rx1 * k) - px0, h = y0 + (int)(ry1 * k) - py0;
      Dmap_Fill(cv, px0, py0, w, t, kDdm_Line[dim], 256);
      Dmap_Fill(cv, px0, py0 + h - t, w, t, kDdm_Line[dim], 256);
      Dmap_Fill(cv, px0, py0, t, h, kDdm_Line[dim], 256);
      Dmap_Fill(cv, px0 + w - t, py0, t, h, kDdm_Line[dim], 256);
    }
  }
}

// Draws a room into the picture, |size| pixels per side from (x0, y0). The walls stay as they
// are (the grid shows through them), and a darker edge outlines the floor. Raised cells get a
// line around them instead.
static void Ddm_DrawRoom(uint32 *pic, int pw, int x0, int y0, int size, int room, int quads) {
  const DdmPlan *p = &g_ddm_plans[room];
  int seen = save_dung_info[room] & 0xf, e = size >= 400 ? 3 : 2, t = size >= 400 ? 2 : 1;
  int stripe = IntMax(2, size / 96);
  bool map = Ddm_HasMap();
  for (int y = 0; y < size; y++) {
    int gy = y * 512 / size;
    uint32 *dst = &pic[(y0 + y) * pw + x0];
    for (int x = 0; x < size; x++) {
      int gx = x * 512 / size, look = Ddm_Look(p, quads, seen, map, gx, gy);
      int kind = look & 0xf, dim = look >> 4;
      if (kind == kCell_Wall)
        continue;
      bool raised = kind == kCell_Raised || kind == kCell_SpikeBlock;
      int d = raised ? t : e, near[4] = {
        Ddm_Look(p, quads, seen, map, (x - d) * 512 / size, gy) & 0xf,
        Ddm_Look(p, quads, seen, map, (x + d) * 512 / size, gy) & 0xf,
        Ddm_Look(p, quads, seen, map, gx, (y - d) * 512 / size) & 0xf,
        Ddm_Look(p, quads, seen, map, gx, (y + d) * 512 / size) & 0xf,
      };
      if (raised) {
        bool side = near[0] != kind || near[1] != kind || near[2] != kind || near[3] != kind;
        dst[x] = side ? kDdm_Line[dim] : kDdm_Colors[dim][kind];
        continue;
      }
      bool edge = near[0] == kCell_Wall || near[1] == kCell_Wall || near[2] == kCell_Wall || near[3] == kCell_Wall;
      if (kind == kCell_Stairs && (y / stripe) & 1)
        kind = kCell_Floor;
      if (kind == kCell_Door && !Ddm_DoorEnd(p, quads, seen, map, gx, gy))
        kind = kCell_Floor;
      uint32 color = kDdm_Colors[dim][kind];
      if (Ddm_PatternAt(kind, gx, gy))
        color = kind == kCell_Spikes ? kDdm_Edge[dim] : kDdm_Pattern[dim];
      dst[x] = edge && kind != kCell_Door ? kDdm_Edge[dim] : color;
    }
  }
  DmapCanvas cv = { pic, pw, pw, 0, x0, y0, x0 + size, y0 + size };
  Ddm_DrawThings(&cv, x0, y0, size, p, quads, seen, map);
}

// Frees the room pictures shown longest ago, other than |keep|, until |bytes| more fit the budget.
static void Ddm_MakeRoomFor(int bytes, const DdmRoomPic *keep) {
  DdmState *s = &g_ddm;
  while (s->pic_bytes + bytes > kDdm_PicBudget) {
    DdmRoomPic *old = NULL;
    for (int i = 0; i < kDdm_Cells25; i++) {
      DdmRoomPic *rp = &s->pics[i];
      if (rp->px && rp != keep && (!old || rp->shown < old->shown))
        old = rp;
    }
    if (!old)
      return;
    s->pic_bytes -= old->bytes;
    free(old->px);
    old->px = NULL, old->bytes = old->size = 0;
  }
}

// Draws the room in |cell| of the shown floor into its picture, |size| pixels per side.
static void Ddm_MakeRoomPic(int cell, int size) {
  DdmState *s = &g_ddm;
  DdmRoomPic *rp = &s->pics[cell];
  int n = size * size, bytes = n * 4;
  if (bytes > rp->bytes) {
    Ddm_MakeRoomFor(bytes - rp->bytes, rp);
    uint32 *px = realloc(rp->px, bytes);
    if (!px)
      return;
    s->pic_bytes += bytes - rp->bytes;
    rp->px = px, rp->bytes = bytes;
  }
  for (int i = 0; i < n; i++)
    rp->px[i] = kDdm_Clear;
  Ddm_DrawRoom(rp->px, size, 0, 0, size, s->room[s->floor][cell], s->quads[s->floor][cell]);
  rp->size = size;
}

// A room picture at (x0, y0), |size| pixels per side: scaled when the picture has another size.
static void Ddm_BlitRoom(DmapCanvas *cv, const DdmRoomPic *rp, int x0, int y0, int size) {
  int xa = IntMax(x0, cv->clip_x0), xb = IntMin(x0 + size, cv->clip_x1);
  int ya = IntMax(y0, cv->clip_y0), yb = IntMin(y0 + size, cv->clip_y1);
  for (int y = ya; y < yb; y++) {
    const uint32 *src = &rp->px[(y - y0) * rp->size / size * rp->size];
    uint32 *dst = &cv->px[y * cv->pitch];
    for (int x = xa; x < xb; x++) {
      uint32 v = src[rp->size == size ? x - x0 : (x - x0) * rp->size / size];
      if (v != kDdm_Clear)
        dst[x] = v;
    }
  }
}

// The grid lines of the floor at (gx, gy), |size| pixels per room.
static void Ddm_DrawGrid(DmapCanvas *cv, int gx, int gy, int size) {
  int cols = Ddm_Cols(), rows = Ddm_Rows(), line = size >= 300 ? 3 : 2;
  for (int i = 0; i <= cols; i++)
    Dmap_Fill(cv, gx + IntMax(IntMin(i * size - line / 2, cols * size - line), 0), gy, line, rows * size, kDdm_Grid, 256);
  for (int i = 0; i <= rows; i++)
    Dmap_Fill(cv, gx, gy + IntMax(IntMin(i * size - line / 2, rows * size - line), 0), cols * size, line, kDdm_Grid, 256);
}

// The rooms of the shown floor that the frame shows. A room without a picture gets one at the
// whole floor's size at once (that is quick). A picture of another size shows scaled until the
// zoom stops, then a few rooms per frame get one at the new size.
static void Ddm_DrawRooms(DmapCanvas *cv, int gx, int gy, int size) {
  DdmState *s = &g_ddm;
  if (s->pics_floor != s->floor) {
    for (int i = 0; i < kDdm_Cells25; i++)
      s->pics[i].size = 0;
    s->pics_floor = s->floor;
  }
  bool still = size == Ddm_StepSize(s->step);
  int made = 0;  // pixels
  for (int r = s->r0; r <= s->r1; r++) {
    for (int c = s->c0; c <= s->c1; c++) {
      int cell = r * 5 + c, x = gx + (c - s->c0) * size, y = gy + (r - s->r0) * size;
      DdmRoomPic *rp = &s->pics[cell];
      if (s->room[s->floor][cell] == 0x0f || x >= cv->clip_x1 || y >= cv->clip_y1 || x + size <= cv->clip_x0 ||
          y + size <= cv->clip_y0)
        continue;
      if (!rp->size)
        Ddm_MakeRoomPic(cell, IntMin(size, Ddm_StepSize(0)));
      else if (rp->size != size && still && made < kDdm_SharpenPixels)
        Ddm_MakeRoomPic(cell, size), made += size * size;
      rp->shown = g_ddm_clock;
      if (rp->size)
        Ddm_BlitRoom(cv, rp, x, y, size);
    }
  }
}

// ---- Drawing

// The top left of the room in |cell| of the grid at (gx, gy).
static void Ddm_CellPos(int cell, int gx, int gy, int size, int *x, int *y) {
  *x = gx + (cell % 5 - g_ddm.c0) * size;
  *y = gy + (cell / 5 - g_ddm.r0) * size;
}

// The boss's room, floor and place in the room, when the compass shows it.
static bool Ddm_Boss(int *room, int *x, int *y) {
  return (link_compass & kUpperBitmasks[g_ddm.dung]) && DungeonMap_BossPlace(g_ddm.dung, room, x, y) &&
         *room < kDdm_Rooms && g_ddm.floor_of[*room] != kDdm_NoFloor && !(save_dung_info[*room] & 0x800);
}

static void Ddm_DrawSkull(DmapCanvas *cv, int x, int y, int scale) {
  Dmap_Disc(cv, x + 0.5f, y + 0.5f, 6.5f * scale, 0x101010, 200);
  Dmap_Disc(cv, x + 0.5f, y + 0.5f, 5.5f * scale, 0xd83048, 256);
  Dmap_Pic(cv, kDdm_SkullPic, x, y, scale - 1, false, 256);
}

// The secrets of this map: those on the shown floor at their place (as the map list's settings
// say), and per floor how many are left. |found| and |total| get the counts of the whole map.
static void Ddm_DrawSecrets(DmapCanvas *cv, int gx, int gy, int size, int *found, int *total,
                            int *floor_left, int *floor_total) {
  int n = Secrets_Count(), scale = size >= 300 ? 3 : 2;
  for (int i = 0; i < n; i++) {
    const Secret *sc = Secrets_Get(i);
    if (!sc->indoors)
      continue;
    int room = DungeonMap_RoomOnMap(sc->where);
    if (room >= kDdm_Rooms || g_ddm.floor_of[room] == kDdm_NoFloor)
      continue;
    bool is_found = Secrets_IsFound(i);
    total[sc->group]++, found[sc->group] += is_found;
    if (!DetailedMap_GroupShown(sc->group))
      continue;
    int f = g_ddm.floor_of[room];
    floor_total[f]++, floor_left[f] += !is_found;
    if (f != g_ddm.floor || !DetailedMap_MarkShown(sc->group, is_found))
      continue;
    int x, y;
    Ddm_CellPos(g_ddm.cell_of[room], gx, gy, size, &x, &y);
    Dmap_Pic(cv, kDmap_GroupPics[sc->group], x + sc->x * size / 512, y + sc->y * size / 512, scale, !is_found,
             is_found ? 256 : 210);
  }
}

// Link's room, framed by corners as on the classic map, and his place in it.
static void Ddm_DrawLink(DmapCanvas *cv, int gx, int gy, int size) {
  int x, y;
  Ddm_CellPos(g_ddm.link_cell, gx, gy, size, &x, &y);
  int len = IntMax(10, size / 5), t = 3;
  for (int i = 0; i < 4; i++) {
    int cx = (i & 1) ? x + size - len : x, cy = (i & 2) ? y + size - t : y;
    Dmap_Fill(cv, cx, cy, len, t, 0xffffff, 256);
    int vx = (i & 1) ? x + size - t : x, vy = (i & 2) ? y + size - len : y;
    Dmap_Fill(cv, vx, vy, t, len, 0xffffff, 256);
  }
  Dmap_LinkMark(cv, x + ((link_x_coord & 0x1ff) + 8) * size / 512.0f, y + ((link_y_coord & 0x1ff) + 12) * size / 512.0f,
                g_ddm_clock);
}

// The floor list: a box per floor, the shown one in gold. Link's floor has his mark, the boss's
// floor the boss with the compass, and each floor how many secrets are left on it.
static void Ddm_DrawFloorList(DmapCanvas *cv, int x0, int y0, const int *floor_left, const int *floor_total,
                              int boss_floor) {
  int floors = Ddm_Floors(), fs = kDmap_FontScale;
  for (int i = 0; i < floors; i++) {
    int f = floors - 1 - i, y = y0 + i * kDdm_ListRow, x = x0 + kDdm_BoxX;
    bool shown = f == g_ddm.floor;
    Dmap_Fill(cv, x, y, kDdm_BoxWidth, kDdm_BoxHeight, shown ? kDdm_Gold : kDdm_Label, 256);
    Dmap_Fill(cv, x + 3, y + 3, kDdm_BoxWidth - 6, kDdm_BoxHeight - 6, shown ? 0x2a3462 : 0x10142a, 256);
    char name[16];
    Ddm_FloorName(f, name, sizeof(name));
    Dmap_Text(cv, x + (kDdm_BoxWidth - Dmap_TextWidth(name, fs)) / 2, y + 3, name, fs, shown ? 0xffffff : kDdm_Label);
    if (f == g_ddm.link_floor) {
      Dmap_Disc(cv, x0 + 13, y + kDdm_BoxHeight / 2, 10, 0xffffff, 256);
      Dmap_Disc(cv, x0 + 13, y + kDdm_BoxHeight / 2, 7, 0x28a848, 256);
    }
    int rx = x + kDdm_BoxWidth + 10;
    if (f == boss_floor && g_ddm_clock % 16 < 10)
      Ddm_DrawSkull(cv, rx + 14, y + kDdm_BoxHeight / 2, 2);
    rx += f == boss_floor ? 34 : 0;
    if (!floor_total[f])
      continue;
    if (!floor_left[f]) {
      Dmap_CheckMark(cv, rx, y + 12, 3, 0xa0f0a0);
      continue;
    }
    char text[8];
    snprintf(text, sizeof(text), "%d", floor_left[f]);
    Dmap_Text(cv, rx, y + 3, text, fs, kDmap_TitleColor);
  }
}

void DetailedDungeonMap_Draw(DmapCanvas *cv) {
  DdmState *s = &g_ddm;
  Dmap_Fill(cv, 0, 0, cv->w, cv->h, kDmap_Frame, 256);
  int mx = kDmap_Side, my = kDmap_Top, mw = cv->w - 2 * kDmap_Side, mh = cv->h - kDmap_Top - kDmap_Bottom;
  // The floor's grid, as big as it fits right of the floor list, in a frame as on the classic map.
  int px = mx + kDdm_ListWidth, pw = mx + mw - px;
  s->space_w = pw - 12, s->space_h = mh - 12;
  if (s->size <= 0) {  // the first draw
    s->step = IntMin(s->step, Ddm_MaxStep());  // another dungeon can have fewer steps
    s->size = Ddm_StepSize(s->step);
    if (s->step > 0 && s->link_floor == s->floor)
      Ddm_ViewLink();
    else if (s->step > 0)
      Ddm_ViewSomeRoom();
  }
  int size = (int)(s->size + 0.5f), fw, fh;
  Ddm_FrameSize(size, &fw, &fh);
  int fx = px + (pw - fw) / 2, fy = my + (mh - fh) / 2;
  float vx = s->cx, vy = s->cy;
  Ddm_ClampView(size, &vx, &vy);
  int gx = fx + fw / 2 - (int)lroundf(vx * size / 512), gy = fy + fh / 2 - (int)lroundf(vy * size / 512);
  Dmap_Fill(cv, fx - 6, fy - 6, fw + 12, fh + 12, kDdm_Label, 256);
  Dmap_Fill(cv, fx - 3, fy - 3, fw + 6, fh + 6, kDdm_FrameDark, 256);
  Dmap_Fill(cv, fx, fy, fw, fh, 0x000000, 256);
  cv->clip_x0 = fx, cv->clip_y0 = fy, cv->clip_x1 = fx + fw, cv->clip_y1 = fy + fh;
  Ddm_DrawGrid(cv, gx, gy, size);
  Ddm_DrawRooms(cv, gx, gy, size);
  int found[kSecretGroups] = { 0 }, total[kSecretGroups] = { 0 };
  int floor_left[kDdm_MaxFloors] = { 0 }, floor_total[kDdm_MaxFloors] = { 0 };
  Ddm_DrawSecrets(cv, gx, gy, size, found, total, floor_left, floor_total);
  int boss_room, boss_x, boss_y, boss_floor = -1;
  if (Ddm_Boss(&boss_room, &boss_x, &boss_y)) {
    boss_floor = s->floor_of[boss_room];
    int x, y;
    Ddm_CellPos(s->cell_of[boss_room], gx, gy, size, &x, &y);
    if (boss_floor == s->floor && g_ddm_clock % 16 < 10)
      Ddm_DrawSkull(cv, x + boss_x * size / 512, y + boss_y * size / 512, size >= 300 ? 4 : 3);
  }
  if (s->link_floor == s->floor)
    Ddm_DrawLink(cv, gx, gy, size);
  cv->clip_x0 = 0, cv->clip_y0 = 0, cv->clip_x1 = cv->w, cv->clip_y1 = cv->h;
  Ddm_DrawFloorList(cv, mx, my + 6, floor_left, floor_total, boss_floor);
  // The title and the buttons.
  int fs = kDmap_FontScale;
  char name[16];
  Ddm_FloorName(s->floor, name, sizeof(name));
  int x = Dmap_Text(cv, kDmap_Side, kDmap_TitleY, kDmap_DungeonNames[s->dung], fs, kDmap_TitleColor);
  Dmap_Text(cv, x + 24, kDmap_TitleY, name, fs, kDdm_Label);
  Dmap_DrawCounts(cv, cv->w - kDmap_Side, kDmap_TitleY, found, total);
  bool zoomed = s->step > 0;
  const char *floor = Ddm_Floors() < 2 ? "" : !zoomed ? "\5 Floor   " : Hud_XHoldsItem() ? "\3 Floor   " : "Select Floor   ";
  char hint[96];
  snprintf(hint, sizeof(hint), "%s%sL R Zoom   %s\2 Close", zoomed ? "\5 Move   " : "", floor,
           s->link_floor >= 0 ? "\4 Link   " : "");
  Dmap_DrawHint(cv, hint);
}

void DetailedDungeonMap_RenderFloor(int dung, int floor, uint8 *pixels, int pitch, int width, int height) {
  Ddm_Setup(dung);
  g_ddm.floor = floor;
  DmapCanvas cv = { (uint32 *)pixels, pitch / 4, width, height, 0, 0, width, height };
  DetailedDungeonMap_Draw(&cv);
}
