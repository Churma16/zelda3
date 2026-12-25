// The horse (key Horse): Rhiannon, a white horse of Link's own.
//
// Link has her once he has the Master Sword, as he has the secret gem. He calls her from the
// item bar (its last tile). She comes into the view and follows him.
// A with her in front of him: Link gets on. In the saddle he moves faster, with his own
// walls, water and ledges, so the horse opens no way that the game keeps shut. B swings the
// sword. Y held: she gallops while she has breath, and runs down the enemies in her way; the
// Y item is not for the saddle. A again: he gets off, and she waits there until he calls.
// At a gallop she leaps a low, thin thing that stops her: a bush, a rock, a fence. She leaps
// only what Link can clear away now, or what he can walk around, so a leap is a shorter way
// and never a new one.
// She stays outdoors and on dry ground: Link leaves the saddle when a door, a
// fall, a ledge or deep water takes him.
//
// Her state is not in RAM: the free block is full (docs/modern-tracker.md). It is g_horse.
// A snapshot file keeps it after the snapshots (zelda_rtl.c), and the file of the save slot
// keeps the place where she is (src/modern_slot.c).
//
// She is not one of the game's sprites. The PPU draws her as actors (snes/ppu.h) with the
// art of src/horse_art.h, among the sprites: in front of Link or behind him.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "modern.h"
#include "modern_slot.h"
#include "assets.h"
#include "player.h"
#include "tile_detect.h"
#include "ancilla.h"
#include "seamless.h"
#include "misc.h"
#include "snes/ppu.h"
#include "horse_art.h"

// Her name: letters only. The call tile shows it in capitals, the message as it is here.
#define kHorse_Name "Rhiannon"

enum {
  kHorse_None,     // Link did not call her yet in this save
  kHorse_Waits,    // she stands where Link left her
  kHorse_Follows,  // she comes to Link and stays near him
  kHorse_Ridden,
};

enum {
  kHorse_RideHeight = 14,  // Link sits this many pixels above his place on foot
  kHorse_RiseStep = 2,     // pixels a frame, as he gets on and off
  kHorse_SeatAbove = 22,   // the saddle's top, in pixels above the ground under it
  kHorse_ReachMin = 4,     // pixels: Link gets on when she is this far in front of him,
  kHorse_Reach = 28,       // up to this far,
  kHorse_ReachSide = 8,    // and no more than this much farther to a side than in front
  kHorse_Near = 24,        // pixels: she stops this near to Link
  kHorse_StepBack = 24,    // pixels: she steps this far from Link when he gets off
  kHorse_TrotFrom = 72,    // pixels: from this far she trots
  kHorse_GallopFrom = 144, // pixels: from this far she gallops
  kHorse_Walk = 24,        // her speeds in 1/16 pixel a frame (Link walks 24, dashes 64)
  kHorse_Trot = 44,
  kHorse_Gallop = 64,
  kHorse_RideNum = 5,      // in the saddle Link's speed is 5/3 of his speed on foot
  kHorse_RideDen = 3,
  kHorse_RideMax = 48,
  kHorse_GallopNum = 8,    // at a gallop it is 8/3, up to the speed of the dash
  kHorse_GallopMax = 64,
  kHorse_Breath = 60,      // her breath, in units
  kHorse_BreathOut = 6,    // a gallop uses a unit each 6 frames: 6 seconds in all
  kHorse_BreathIn = 4,     // a unit comes back each 4 frames: 4 seconds
  kHorse_Rested = 40,      // out of breath, she gallops again when this much or less is spent
  kHorse_MeterW = 18,      // the breath meter under her, in pixels
  kHorse_MeterH = 4,
  kHorse_LeapFrames = 14,  // a leap takes 14 frames
  kHorse_LeapHeight = 12,  // and is 12 pixels high in the middle
  kHorse_LeapSolid = 5,    // the landing is at most 5 nodes of 8 pixels away over a fence or
  kHorse_LeapMax = 6,      // a low wall, and 6 over bushes and rocks: things of 24 and 32 pixels
  kHorse_LeapSlack = 64,   // a landing farther from Link than this is not a leap of his
  kHorse_ShadowW = 20,     // her shadow in a leap
  kHorse_ShadowH = 5,
  kHorse_SoundLeap = 32,   // the sounds of a hop off a ledge
  kHorse_SoundLand = 33,
  kHorse_RaceArea = 0x28,  // the maze race (and the digging game, 0x68): the fences are the game
  kHorse_FieldW = 128,     // the way to Link: nodes of 8 pixels around him
  kHorse_FieldH = 96,
  kHorse_LostFrames = 90,  // with no way to Link for this long, she comes in from the side
  kHorse_SoundCall = 19,   // the flute's sound
  kHorse_SoundNoWay = 60,  // the sound of an item that does nothing
  kHorse_SoundMount = 32,  // the sound of a hop
};

// Her place is a position of Link's: the top left of his 16x16 box. The ground under her
// is the 16x16 pixels below (x, y + 8), as for him. This struct is the saved state: it has
// 20 bytes and no padding.
typedef struct Horse {
  uint8 mode;
  uint8 world;  // 0 or 0x40, as the area numbers of her world
  uint8 dir : 2;   // 0 up, 1 down, 2 left, 3 right (link_direction_facing >> 1)
  uint8 leap : 6;  // ridden: the frames of a leap that are left. Its landing is the goal.
  uint8 rise;   // how high Link sits now, in pixels
  uint16 x, y;
  uint16 goal_x, goal_y;  // the place she goes to next, when has_goal
  uint8 has_goal : 1;
  uint8 tired : 1;  // out of breath: no gallop until she is rested
  uint8 spent : 6;  // the breath that she used, 0 to kHorse_Breath
  uint8 sub;    // sixteenths of a pixel of her way that are left over
  uint8 step;   // counts up while she moves, for the legs
  uint8 lost;   // frames with no way to Link
  uint16 safe_x, safe_y;  // ridden: the last place on ground where she can stand
} Horse;

static Horse g_horse;
static uint32 g_horse_slot_gen;
// One step in each direction (0 up, 1 down, 2 left, 3 right).
static const int8 kHorse_DirX[4] = { 0, 0, -1, 1 }, kHorse_DirY[4] = { -1, 1, 0, 0 };
// The step that the frame on the screen shows. Link's sprite is made before she moves.
static uint8 g_horse_step_shown;
// She gallops in this frame. Link's speed code sets it, the end of the frame clears it.
static bool g_horse_gallops;
// She moved at a gallop, or leaped, in her last frame, with Link or on her way to him: her
// picture and Link's height are those of the gallop. At a wall she stands, also with Y held.
static bool g_horse_galloped;
// The same for the frame on the screen, as the step.
static bool g_horse_gallop_shown;
// Link's turn moved her leap on in this frame.
static bool g_horse_leaped;

// One view of her: the art's rows, its size, twice the column of the middle of the saddle,
// and the saddle's top row. Rows from there down draw over Link in the saddle.
typedef struct HorseView {
  const char *const *rows;
  uint8 w, h, seat_x2, seat_y;
  uint8 *pixels;
} HorseView;

// The G views are the gallop: its four poses from the side (wider, for her tail and legs),
// and her legs gathered under her from the front and from behind.
enum {
  kView_Side0, kView_Side1, kView_Side2, kView_SideG0, kView_SideG1, kView_SideG2, kView_SideG3,
  kView_Down0, kView_Down1, kView_DownG, kView_Up0, kView_Up1, kView_UpG, kView_Count
};

static uint8 g_horse_pixels[3 * 42 * 32 + 4 * 50 * 32 + 6 * 24 * 38];
static HorseView g_horse_views[kView_Count] = {
  { kHorseArt_Side0, 42, 32, 33, 8 }, { kHorseArt_Side1, 42, 32, 33, 8 }, { kHorseArt_Side2, 42, 32, 33, 8 },
  { kHorseArt_SideG0, 50, 32, 43, 8 }, { kHorseArt_SideG1, 50, 32, 43, 8 },
  { kHorseArt_SideG2, 50, 32, 43, 8 }, { kHorseArt_SideG3, 50, 32, 43, 8 },
  { kHorseArt_Down0, 24, 38, 24, 5 }, { kHorseArt_Down1, 24, 38, 24, 5 }, { kHorseArt_DownG, 24, 38, 24, 5 },
  { kHorseArt_Up0, 24, 38, 24, 12 }, { kHorseArt_Up1, 24, 38, 24, 12 }, { kHorseArt_UpG, 24, 38, 24, 12 },
};
static uint16 g_horse_cgram[2][16];  // her colors in the Light World, then in the Dark World
static bool g_horse_art_ready;

static uint8 Horse_ArtColor(char c) {
  const char *p = c == '.' ? NULL : strchr(kHorseArt_Letters, c);
  return p ? (uint8)(p - kHorseArt_Letters) + 1 : 0;
}

static void Horse_PrepareArt(void) {
  if (g_horse_art_ready)
    return;
  g_horse_art_ready = true;
  uint8 *dst = g_horse_pixels;
  for (int i = 0; i < kView_Count; i++) {
    HorseView *v = &g_horse_views[i];
    v->pixels = dst;
    for (int y = 0; y < v->h; y++)
      for (int x = 0; x < v->w; x++)
        *dst++ = Horse_ArtColor(v->rows[y][x]);
  }
  for (int w = 0; w < 2; w++) {
    for (int i = 0; i < (int)countof(kHorseArt_Colors[w]); i++) {
      uint32 c = kHorseArt_Colors[w][i];
      g_horse_cgram[w][i + 1] = (c >> 19 & 31) | (c >> 11 & 31) << 5 | (c >> 3 & 31) << 10;
    }
  }
}

static bool Horse_On(void) {
  return (enhanced_features1 & kFeatures1_Horse) != 0;
}

static uint8 Horse_World(void) {
  return BYTE(overworld_screen_index) & 0x40;
}

// Link is in an area of the overworld that has a place in the world (not the Master Sword's
// grove or another special area).
static bool Horse_Outdoors(void) {
  return !player_is_indoors && BYTE(overworld_screen_index) < 0x80;
}

static bool Horse_GameRuns(void) {
  return main_module_index == 9 && submodule_index == 0;
}

// ---- The ground

// Can the game read the ground at this world pixel? In the current area, and with the
// seamless overworld in the open areas that its window holds.
static bool Horse_GroundKnown(int x, int y) {
  if ((unsigned)x >= 4096 || (unsigned)y >= 4096)
    return false;
  if (Seamless_HasWindow())
    return Seamless_SpriteTileOpen(x, y);
  int a = BYTE(overworld_screen_index) & 0x3f;
  unsigned size = kOverworldMapIsSmall[a] ? 512 : 1024;
  return (unsigned)(x - kOverworld_OffsetBaseX[a]) < size && (unsigned)(y - kOverworld_OffsetBaseY[a]) < size;
}

// The ground of a tile, for her. Open: she can stand on it. A slope is the diagonal edge of
// a wall: half of the tile is open.
enum { kGround_Shut, kGround_Open, kGround_Slope };

// The ground of tile (tx, ty) of 8 pixels. Open are flat ground, shallow water, grass and
// stairs.
static uint8 Horse_Ground(int tx, int ty) {
  if (!Horse_GroundKnown(tx * 8, ty * 8))
    return kGround_Shut;
  switch (Overworld_GetTileAttributeAtLocation(tx, ty * 8)) {
  case 0x00: case 0x09: case 0x40: case 0x48: case 0x4a:
  case 0x1d: case 0x1e: case 0x1f: case 0x22:
    return kGround_Open;
  case 0x10: case 0x11: case 0x12: case 0x13:
  case 0x18: case 0x19: case 0x1a: case 0x1b:
    return kGround_Slope;
  default:
    return kGround_Shut;
  }
}

static bool Horse_TileOpen(int tx, int ty) {
  return Horse_Ground(tx, ty) == kGround_Open;
}

// Node (i, j) is the place x = 8 * i, y = 8 * j - 8, where she stands on the four tiles
// (i, j) to (i + 1, j + 1).
static int Horse_NodeI(int x) { return (x + 4) >> 3; }
static int Horse_NodeJ(int y) { return (y + 12) >> 3; }

static bool Horse_NodeOpen(int i, int j) {
  return Horse_TileOpen(i, j) && Horse_TileOpen(i + 1, j) && Horse_TileOpen(i, j + 1) && Horse_TileOpen(i + 1, j + 1);
}

// The way to Link: g_horse_field has, for each node around him, 1 + the count of steps from
// the node to him, or 0 when there is no way. It is made again from the ground each frame
// that she needs it (about 0.1 ms), so it is not part of the saved state, and a loaded state
// plays as the state that it came from.
static uint16 g_horse_field[kHorse_FieldH][kHorse_FieldW];
static uint8 g_horse_field_ground[kHorse_FieldH + 1][kHorse_FieldW + 1];  // the ground of its tiles
static int g_horse_field_i0, g_horse_field_j0;

static int Horse_Field(int i, int j) {
  i -= g_horse_field_i0, j -= g_horse_field_j0;
  return (unsigned)i < kHorse_FieldW && (unsigned)j < kHorse_FieldH ? g_horse_field[j][i] : 0;
}

static uint8 Horse_FieldGround(int i, int j) {
  i -= g_horse_field_i0, j -= g_horse_field_j0;
  return (unsigned)i <= kHorse_FieldW && (unsigned)j <= kHorse_FieldH ? g_horse_field_ground[j][i] : kGround_Shut;
}

// Can she step over a corner, from node (i, j) to node (i + sx, j + sy)? Her box cuts the
// two tiles beside the way. They must be open, or slopes: then the way is a diagonal
// passage, and the open halves are on her side.
static bool Horse_CornerOpen(int i, int j, int sx, int sy) {
  return Horse_FieldGround(i + (sx > 0 ? 2 : -1), j + (sy > 0 ? 0 : 1)) != kGround_Shut &&
         Horse_FieldGround(i + (sx > 0 ? 0 : 1), j + (sy > 0 ? 2 : -1)) != kGround_Shut;
}

static void Horse_BuildField(void) {
  static uint8 node_open[kHorse_FieldH][kHorse_FieldW];
  static uint16 queue[kHorse_FieldH * kHorse_FieldW];
  int i0 = Horse_NodeI(link_x_coord) - kHorse_FieldW / 2, j0 = Horse_NodeJ(link_y_coord) - kHorse_FieldH / 2;
  g_horse_field_i0 = i0, g_horse_field_j0 = j0;
  uint8 (*ground)[kHorse_FieldW + 1] = g_horse_field_ground;
  for (int j = 0; j <= kHorse_FieldH; j++)
    for (int i = 0; i <= kHorse_FieldW; i++)
      ground[j][i] = Horse_Ground(i0 + i, j0 + j);
  for (int j = 0; j < kHorse_FieldH; j++)
    for (int i = 0; i < kHorse_FieldW; i++)
      node_open[j][i] = ground[j][i] == kGround_Open && ground[j][i + 1] == kGround_Open &&
                        ground[j + 1][i] == kGround_Open && ground[j + 1][i + 1] == kGround_Open;
  memset(g_horse_field, 0, sizeof(g_horse_field));
  // From Link's node outward, a ring of nodes at a time. His own node counts as open.
  int head = 0, tail = 0;
  g_horse_field[kHorse_FieldH / 2][kHorse_FieldW / 2] = 1;
  queue[tail++] = (kHorse_FieldH / 2) * kHorse_FieldW + kHorse_FieldW / 2;
  static const int8 kDx[8] = { 0, 0, -1, 1, -1, 1, -1, 1 }, kDy[8] = { -1, 1, 0, 0, -1, -1, 1, 1 };
  while (head != tail) {
    int n = queue[head++], i = n % kHorse_FieldW, j = n / kHorse_FieldW, d = g_horse_field[j][i];
    for (int k = 0; k < 8; k++) {
      int ni = i + kDx[k], nj = j + kDy[k];
      if ((unsigned)ni >= kHorse_FieldW || (unsigned)nj >= kHorse_FieldH || !node_open[nj][ni] ||
          g_horse_field[nj][ni])
        continue;
      if (k >= 4 && !Horse_CornerOpen(i0 + i, j0 + j, kDx[k], kDy[k]))
        continue;
      g_horse_field[nj][ni] = d + 1;
      queue[tail++] = nj * kHorse_FieldW + ni;
    }
  }
}

// The direction that faces a place (dx, dy) away.
static uint8 Horse_DirTo(int dx, int dy) {
  return abs(dx) >= abs(dy) ? (dx < 0 ? 2 : 3) : (dy < 0 ? 0 : 1);
}

// ---- Calling her

// She comes in from outside the view: the place nearest to Link, on her way to him, where
// the view does not show her. With no such place she starts at the far end of the way.
// Returns false, and leaves her where she is, when no ground of hers leads to Link: he
// swims, or he stands on a rock in the water.
static bool Horse_Arrive(void) {
  Horse_BuildField();
  int left, right, top, bottom;
  Screen_Range(&left, &right, &top, &bottom);
  int view_x0 = BG2HOFS_copy2 - left - 48, view_x1 = BG2HOFS_copy2 + 256 + right + 32;
  int view_y0 = BG2VOFS_copy2 - top - 40, view_y1 = BG2VOFS_copy2 + 224 + bottom + 16;
  int best_out = 0, best_in = 0, out_i = 0, out_j = 0, in_i = kHorse_FieldW / 2, in_j = kHorse_FieldH / 2;
  for (int j = 0; j < kHorse_FieldH; j++) {
    for (int i = 0; i < kHorse_FieldW; i++) {
      int d = g_horse_field[j][i];
      if (d == 0)
        continue;
      int x = (g_horse_field_i0 + i) * 8, y = (g_horse_field_j0 + j) * 8 - 8;
      bool out = x < view_x0 || x >= view_x1 || y < view_y0 || y >= view_y1;
      if (out && (best_out == 0 || d < best_out))
        best_out = d, out_i = i, out_j = j;
      if (d > best_in)
        best_in = d, in_i = i, in_j = j;
    }
  }
  if (best_out == 0) {
    if (best_in <= 1) {
      g_horse.lost = 1;
      return false;
    }
    out_i = in_i, out_j = in_j;
  }
  g_horse.x = (g_horse_field_i0 + out_i) * 8;
  g_horse.y = (g_horse_field_j0 + out_j) * 8 - 8;
  g_horse.world = Horse_World();
  g_horse.has_goal = 0;
  g_horse.lost = 0;
  g_horse.sub = 0;
  g_horse.dir = Horse_DirTo((int)link_x_coord - g_horse.x, (int)link_y_coord - g_horse.y);
  return true;
}

// Link has her once he has the Master Sword, as he has the secret gem (src/secret_gem.c).
// The flag stays when the sword goes to the smiths.
static bool Horse_Owned(void) {
  return (savegame_has_master_sword_flags & 0x40) != 0;
}

bool Horse_CanCall(void) {
  return Horse_On() && Horse_Owned() && main_module_index == 9 && Horse_Outdoors() &&
         g_horse.mode != kHorse_Ridden && !link_is_bunny_mirror;
}

const char *Horse_Name(void) {
  return kHorse_Name;
}

const char *Horse_CallName(void) {
  static char name[] = "CALL " kHorse_Name;
  for (char *p = name; *p; p++)
    *p = *p >= 'a' && *p <= 'z' ? *p - 'a' + 'A' : *p;
  return name;
}

// She starts to come to Link: from where she stands when there is a way from there, else in
// from the side of the view. When she can do neither but stands near him, she stays there
// and comes when there is a way. False when she can't come at all.
static bool Horse_Come(void) {
  Horse_BuildField();
  bool near = g_horse.mode != kHorse_None && g_horse.world == Horse_World() &&
              Horse_GroundKnown(g_horse.x + 8, g_horse.y + 16);
  bool way = near && Horse_Field(Horse_NodeI(g_horse.x), Horse_NodeJ(g_horse.y)) != 0;
  if (!way && !Horse_Arrive() && !near) {
    g_horse.lost = 0;
    return false;
  }
  g_horse.mode = kHorse_Follows;
  g_horse.has_goal = 0;
  g_horse.lost = 0;
  g_horse.rise = 0;
  return true;
}

void Horse_Call(void) {
  if (Horse_CanCall())
    Ancilla_Sfx2_Near(Horse_Come() ? kHorse_SoundCall : kHorse_SoundNoWay);
}

// The first time Link is outdoors with the Master Sword, she comes by herself. When she
// stands by him, a message says who she is (src/earned.c). It shows once per save slot.
static void Horse_FirstMeeting(void) {
  if (Earned_Told(kEarned_Horse) || main_module_index != 9 || player_is_indoors)
    return;
  if (g_horse.mode == kHorse_Ridden) {
    Earned_Tell(kEarned_Horse);
  } else if (g_horse.mode == kHorse_Follows) {
    int dx = (int)link_x_coord - g_horse.x, dy = (int)link_y_coord - g_horse.y;
    if (g_horse.world == Horse_World() && IntMax(abs(dx), abs(dy)) <= kHorse_Near)
      Earned_Tell(kEarned_Horse);
  } else if (Horse_CanCall() && Horse_GameRuns() && !(frame_counter & 31)) {
    Horse_Come();
  }
}

// ---- Following Link

// She has no way to Link. After some frames, or |now|, she comes in again.
static void Horse_NoWay(bool now) {
  if (now || ++g_horse.lost >= kHorse_LostFrames)
    Horse_Arrive();
}

// Moves her toward her goal at |speed| sixteenths of a pixel a frame. With |turn| she faces
// the way she goes. Returns true when she is there.
static bool Horse_MoveToGoal(int speed, bool turn) {
  int dx = (int)g_horse.goal_x - g_horse.x, dy = (int)g_horse.goal_y - g_horse.y;
  speed += g_horse.sub;
  g_horse.sub = speed & 15;
  int pixels = speed >> 4;
  if (dx != 0 && dy != 0)
    pixels = (pixels * 3 + 2) / 4;  // a step over a corner is longer
  // She keeps her facing while it is one of the two directions of the step.
  bool keeps = dx * kHorse_DirX[g_horse.dir] > 0 || dy * kHorse_DirY[g_horse.dir] > 0;
  if (turn && !keeps && (dx != 0 || dy != 0))
    g_horse.dir = Horse_DirTo(dx, dy);
  g_horse.x += dx < 0 ? -IntMin(-dx, pixels) : IntMin(dx, pixels);
  g_horse.y += dy < 0 ? -IntMin(-dy, pixels) : IntMin(dy, pixels);
  return g_horse.x == g_horse.goal_x && g_horse.y == g_horse.goal_y;
}

static void Horse_Follow(void) {
  int dx = (int)link_x_coord - g_horse.x, dy = (int)link_y_coord - g_horse.y;
  int dist = IntMax(abs(dx), abs(dy));
  if (dist <= kHorse_Near) {
    // She stands and looks at him.
    if (dist >= 8)
      g_horse.dir = Horse_DirTo(dx, dy);
    g_horse.has_goal = 0;
    g_horse.lost = 0;
    return;
  }
  if (!Horse_GroundKnown(g_horse.x + 8, g_horse.y + 16)) {
    // Link went on to an area that does not hold her place: she comes in again.
    Horse_NoWay(g_horse.lost == 0);
    return;
  }
  Horse_BuildField();
  if (!g_horse.has_goal) {
    // The node beside hers that is nearest to Link.
    int i = Horse_NodeI(g_horse.x), j = Horse_NodeJ(g_horse.y), best = Horse_Field(i, j), bi = i, bj = j;
    if (best == 0) {
      Horse_NoWay(false);
      return;
    }
    static const int8 kDx[8] = { 0, 0, -1, 1, -1, 1, -1, 1 }, kDy[8] = { -1, 1, 0, 0, -1, -1, 1, 1 };
    for (int k = 0; k < 8; k++) {
      int d = Horse_Field(i + kDx[k], j + kDy[k]);
      if (d == 0 || d >= best)
        continue;
      if (k >= 4 && !Horse_CornerOpen(i, j, kDx[k], kDy[k]))
        continue;
      best = d, bi = i + kDx[k], bj = j + kDy[k];
    }
    g_horse.goal_x = bi * 8, g_horse.goal_y = bj * 8 - 8;
    g_horse.has_goal = 1;
    g_horse.lost = 0;
  }
  bool trot = dist >= kHorse_TrotFrom, gallop = dist >= kHorse_GallopFrom;
  if (Horse_MoveToGoal(gallop ? kHorse_Gallop : trot ? kHorse_Trot : kHorse_Walk, true))
    g_horse.has_goal = 0;
  g_horse.step += gallop ? 4 : trot ? 2 : 1;
  g_horse_galloped = gallop;
}

// Link got off: she steps back from him, or to a side when the ground behind her is not
// hers. So he does not stand in her, and A is free for the thing in front of him.
static void Horse_StepFromLink(void) {
  static const int8 kBack[3] = { -1, 0, 0 }, kSide[3] = { 0, -1, 1 };
  int fx = kHorse_DirX[g_horse.dir], fy = kHorse_DirY[g_horse.dir];
  g_horse.has_goal = 0;
  for (int k = 0; k < 3; k++) {
    int sx = kBack[k] * fx + kSide[k] * fy, sy = kBack[k] * fy + kSide[k] * fx;
    bool open = true;
    for (int far = 8; far <= kHorse_StepBack; far += 8)
      open = open && Horse_NodeOpen(Horse_NodeI(g_horse.x + sx * far), Horse_NodeJ(g_horse.y + sy * far));
    if (open) {
      g_horse.goal_x = g_horse.x + sx * kHorse_StepBack, g_horse.goal_y = g_horse.y + sy * kHorse_StepBack;
      g_horse.has_goal = 1;
      return;
    }
  }
}

// ---- Riding

// The states of Link that the saddle holds: on the ground, the spin attack, and the push
// back of a hit (she goes back with him).
static bool Horse_RideOk(void) {
  int mod = main_module_index == 14 ? saved_module_for_menu : main_module_index;
  uint8 state = link_player_handler_state;
  return mod == 9 && Horse_Outdoors() && g_horse.world == Horse_World() &&
         (state == kPlayerState_Ground || state == kPlayerState_SpinAttacking ||
          state == kPlayerState_SpinAttackMotion || state == kPlayerState_RecoilWall ||
          state == kPlayerState_RecoilOther) &&
         !link_is_bunny_mirror && !link_is_in_deep_water && link_visibility_status != 12 &&
         !flag_is_link_immobilized;
}

// Link gets on when she is in front of him, as he reads a sign that he faces. So A stays
// free for a lift, a talk or a dash while she follows behind him.
static bool Horse_InReach(void) {
  int dx = g_horse.x - (int)link_x_coord, dy = g_horse.y - (int)link_y_coord;
  int d = link_direction_facing >> 1 & 3;
  int ahead = dx * kHorse_DirX[d] + dy * kHorse_DirY[d], side = dx * kHorse_DirY[d] + dy * kHorse_DirX[d];
  return ahead >= kHorse_ReachMin && ahead <= kHorse_Reach && abs(side) <= ahead + kHorse_ReachSide;
}

static bool Horse_CanMount(void) {
  if (g_horse.mode != kHorse_Waits && g_horse.mode != kHorse_Follows)
    return false;
  return Horse_GameRuns() && Horse_RideOk() && link_player_handler_state == kPlayerState_Ground &&
         !link_auxiliary_state && !link_incapacitated_timer && !link_item_in_hand &&
         !link_position_mode && !link_pose_for_item && !(button_mask_b_y & 0x80) && Horse_InReach();
}

static bool Horse_Riding(void) {
  return Horse_On() && g_horse.mode == kHorse_Ridden;
}

bool Horse_TakesAPress(void) {
  if (!Horse_On() || g_horse.mode == kHorse_None)
    return false;
  bool press = (filtered_joypad_L & kJoypadL_A) != 0;
  if (g_horse.mode == kHorse_Ridden) {
    // A gets off. The saddle has no lift, no pull and no dash.
    if (press && g_horse.rise == kHorse_RideHeight) {
      g_horse.mode = kHorse_Waits;
      Horse_StepFromLink();
      filtered_joypad_L &= ~kJoypadL_A;
      Ancilla_Sfx2_Near(kHorse_SoundMount + 1);
    }
    return true;
  }
  if (!press || !Horse_CanMount())
    return false;
  g_horse.mode = kHorse_Ridden;
  g_horse.has_goal = 0;
  g_horse.safe_x = g_horse.x, g_horse.safe_y = g_horse.y;
  filtered_joypad_L &= ~kJoypadL_A;
  Ancilla_Sfx2_Near(kHorse_SoundMount);
  return true;
}

bool Horse_BlocksItems(void) {
  return Horse_Riding();
}

// The legs: stand, stride, stand, the other stride.
static int Horse_Phase(uint8 step) {
  return step >> 3 & 3;
}

// The gallop has four poses, each for four frames: her legs gathered and crossed under her,
// her hind legs land, her legs stretched out, her front legs carry her. A leap shows the last
// three: she takes off, flies and lands. -1: she does not gallop.
static int Horse_GallopPose(uint8 step, bool gallops) {
  if (g_horse.leap)
    return g_horse.leap > 9 ? 1 : g_horse.leap > 4 ? 2 : 3;
  return gallops ? step >> 4 & 3 : -1;
}

// Her body rises in a stride, and Link with it: a pixel, and two with her legs gathered.
static int Horse_Lift(uint8 step, bool gallops) {
  static const uint8 kLift[4] = { 2, 1, 0, 1 };
  int pose = Horse_GallopPose(step, gallops);
  return pose >= 0 ? kLift[pose] : Horse_Phase(step) & 1;
}

// How high she is in a leap, in pixels: an arc over its frames.
static int Horse_LeapHeight(void) {
  int f = g_horse.leap;
  return 4 * kHorse_LeapHeight * f * (kHorse_LeapFrames - f) / (kHorse_LeapFrames * kHorse_LeapFrames);
}

uint8 Horse_RideHeight(void) {
  if (!Horse_On())
    return 0;
  return g_horse.rise + (g_horse.rise == kHorse_RideHeight ? Horse_Lift(g_horse.step, g_horse_galloped) : 0) + Horse_LeapHeight();
}

uint8 Horse_RideSpeed(uint8 speed) {
  if (!Horse_Riding() || g_horse.rise != kHorse_RideHeight)
    return speed;
  // Y held: she gallops, while she has breath.
  g_horse_gallops = (joypad1H_last & kJoypadH_Y) && (link_direction & 0xf) && !g_horse.tired &&
                    link_player_handler_state == kPlayerState_Ground;
  if (g_horse_gallops)
    return IntMin(speed * kHorse_GallopNum / kHorse_RideDen, kHorse_GallopMax);
  return IntMin(speed * kHorse_RideNum / kHorse_RideDen, kHorse_RideMax);
}

// At a gallop she runs down what is in her way: the hit of the dash with the sword. A swing
// of the sword keeps its own hit.
bool Horse_Charges(void) {
  return g_horse_gallops && !button_b_frames && (uint8)(link_sword_type - 1) < 4;
}

// ---- The leap

// What a tile is for a leap. Clear: Link can lift it or break it now, so the leap opens no
// way. Low and Solid: things that he cannot clear, so she leaps them only where he can walk
// around them.
enum { kLeap_Clear = 1, kLeap_Low = 2, kLeap_Solid = 4 };

static uint8 Horse_LeapTile(uint8 attr) {
  switch (attr) {
  case 0x50: case 0x51: case 0x54:  // a bush, a sign
    return kLeap_Clear;
  case 0x52: case 0x55:  // a light rock
    return link_item_gloves >= 1 ? kLeap_Clear : kLeap_Low;
  case 0x53: case 0x56:  // a dark rock
    return link_item_gloves >= 2 ? kLeap_Clear : kLeap_Low;
  case 0x57:  // a pile of rocks, for the dash
    return link_item_boots ? kLeap_Clear : kLeap_Low;
  case 0x01: case 0x02: case 0x03: case 0x27:  // a fence, a low wall, a post
    return kLeap_Solid;
  default:
    return 0;
  }
}

// The place where a leap from Link's place in direction |dir| ends, on the next ground of
// hers behind the thing that stops her. False: nothing to leap, or it is too thick, or not
// low, or the leap would open a way.
static bool Horse_LeapTo(uint8 dir, uint16 *to_x, uint16 *to_y) {
  int i = Horse_NodeI(link_x_coord), j = Horse_NodeJ(link_y_coord), kinds = 0;
  for (int k = 1; k <= kHorse_LeapMax; k++) {
    int ni = i + k * kHorse_DirX[dir], nj = j + k * kHorse_DirY[dir];
    bool open = true;
    for (int t = 0; t < 4; t++) {
      int tx = ni + (t & 1), ty = nj + (t >> 1);
      if (Horse_TileOpen(tx, ty))
        continue;
      uint8 kind = Horse_GroundKnown(tx * 8, ty * 8) ? Horse_LeapTile(Overworld_GetTileAttributeAtLocation(tx, ty * 8)) : 0;
      if (!kind)
        return false;
      kinds |= kind, open = false;
    }
    if (!open)
      continue;
    // The landing stays in Link's area, a tile from its edge: no area change in the air.
    int a = BYTE(overworld_screen_index) & 0x3f, x = ni * 8, y = nj * 8 - 8;
    unsigned size = (kOverworldMapIsSmall[a] ? 512 : 1024) - 48;
    if (k == 1 || (kinds & kLeap_Solid) && k > kHorse_LeapSolid ||
        (unsigned)(x - kOverworld_OffsetBaseX[a] - 16) >= size || (unsigned)(y - kOverworld_OffsetBaseY[a] - 8) >= size)
      return false;
    if (kinds != kLeap_Clear) {
      if (a == kHorse_RaceArea)
        return false;
      Horse_BuildField();
      if (!Horse_Field(ni, nj))
        return false;
    }
    *to_x = x, *to_y = y;
    return true;
  }
  return false;
}

// A wall stopped her at a gallop. She leaps it when Link holds one direction and has his
// hands free.
static void Horse_TryLeap(void) {
  static const uint8 kDirOfPad[9] = { 4, 3, 2, 4, 1, 4, 4, 4, 0 };  // right 1, left 2, down 4, up 8
  uint8 pad = link_direction & 0xf, dir = pad <= 8 ? kDirOfPad[pad] : 4;
  uint16 x, y;
  if (dir == 4 || link_auxiliary_state || link_incapacitated_timer || (button_mask_b_y & 0x80) ||
      !Horse_LeapTo(dir, &x, &y))
    return;
  g_horse.dir = dir;
  g_horse.leap = kHorse_LeapFrames;
  g_horse.goal_x = x, g_horse.goal_y = y;
  Ancilla_Sfx2_Near(kHorse_SoundLeap);
}

// Link's turn while she leaps: both go a part of the way to the landing, through what is
// between. Nothing else of his turn runs. False: no leap.
bool Horse_LeapStep(void) {
  if (!g_horse.leap || g_horse.mode != kHorse_Ridden)
    return false;
  int dx = g_horse.goal_x - link_x_coord, dy = g_horse.goal_y - link_y_coord;
  if (abs(dx) > kHorse_LeapSlack || abs(dy) > kHorse_LeapSlack) {
    g_horse.leap = 0;  // not the place that the leap began at
    return false;
  }
  int f = g_horse.leap--;
  link_x_coord += dx / f, link_y_coord += dy / f;
  link_x_vel = dx / f, link_y_vel = dy / f;  // for the camera
  g_horse_leaped = true;
  if (!g_horse.leap)
    Ancilla_Sfx2_Near(kHorse_SoundLand);
  return true;
}

// A gallop uses her breath; it comes back when she does not gallop, with a rider or without.
static void Horse_Breathe(void) {
  if (!Horse_GameRuns())
    return;
  if (g_horse_gallops) {
    if (!(frame_counter % kHorse_BreathOut) && ++g_horse.spent >= kHorse_Breath)
      g_horse.tired = 1;
  } else if (g_horse.spent && !(frame_counter % kHorse_BreathIn)) {
    if (--g_horse.spent <= kHorse_Rested)
      g_horse.tired = 0;
  }
}

// Dust behind her hooves at a gallop: the dust of the dash.
static void Horse_Dust(void) {
  int k = Ancilla_AddAncilla(0x1e, 1);
  if (k < 0)
    return;
  ancilla_step[k] = 1, ancilla_item_to_link[k] = 0, ancilla_timer[k] = 3;
  ancilla_dir[k] = g_horse.dir;
  Ancilla_SetXY(k, g_horse.x + 4 - 18 * kHorse_DirX[g_horse.dir], g_horse.y + 18 - 14 * kHorse_DirY[g_horse.dir]);
}

static int Horse_Approach(int from, int to, int step) {
  return from < to ? IntMin(from + step, to) : IntMax(from - step, to);
}

static void Horse_Ride(void) {
  if (!Horse_RideOk()) {
    // A fall, a ledge, a door or deep water took Link. She waits at the last place on
    // ground of her own.
    g_horse.mode = kHorse_Waits;
    g_horse.rise = 0;
    g_horse.leap = 0;
    g_horse.x = g_horse.safe_x, g_horse.y = g_horse.safe_y;
    return;
  }
  if (main_module_index != 9)
    return;  // a text box or a menu
  uint16 x = g_horse.x, y = g_horse.y;
  if (g_horse.rise < kHorse_RideHeight) {
    // Link gets on: she steps under him.
    g_horse.rise = IntMin(g_horse.rise + kHorse_RiseStep, kHorse_RideHeight);
    g_horse.x = Horse_Approach(x, link_x_coord, 4);
    g_horse.y = Horse_Approach(y, link_y_coord, 4);
    if (g_horse.rise == kHorse_RideHeight)
      g_horse.x = link_x_coord, g_horse.y = link_y_coord;
  } else {
    g_horse.x = link_x_coord, g_horse.y = link_y_coord;
  }
  if (g_horse.x == x && g_horse.y == y) {
    // A wall stops her. At a gallop she leaps it, when she can.
    if (g_horse_gallops && Horse_GameRuns())
      Horse_TryLeap();
    g_horse_gallops = false;
  } else if (!g_horse.leap) {
    g_horse.step += g_horse_gallops ? 4 : 2;
  }
  if (g_horse_gallops && !(frame_counter & 3))
    Horse_Dust();
  if (link_player_handler_state == kPlayerState_Ground && !g_horse.leap)
    g_horse.dir = link_direction_facing >> 1 & 3;
  if (g_horse.rise == kHorse_RideHeight && Horse_NodeOpen(Horse_NodeI(g_horse.x), Horse_NodeJ(g_horse.y)))
    g_horse.safe_x = g_horse.x, g_horse.safe_y = g_horse.y;
}

// ---- Each frame

// A frame of hers with no rider.
static void Horse_OnFoot(void) {
  if (!Horse_GameRuns() || !Horse_Outdoors())
    return;
  if (g_horse.mode == kHorse_Follows && g_horse.world != Horse_World()) {
    // She does not go through the mirror: in the other world she waits.
    g_horse.mode = kHorse_Waits;
    g_horse.has_goal = 0;
  } else if (g_horse.mode == kHorse_Follows) {
    Horse_Follow();
  } else if (g_horse.mode == kHorse_Waits && g_horse.has_goal && g_horse.world == Horse_World()) {
    // Link got off: she steps from him, and looks the way she looked.
    if (Horse_MoveToGoal(kHorse_Walk, false))
      g_horse.has_goal = 0;
    g_horse.step++;
  }
}

static void Horse_FromSlot(void) {
  const ModernSlotData *d = ModernSlot_Data();
  memset(&g_horse, 0, sizeof(g_horse));
  if (!(d->horse_flags & 1))
    return;
  g_horse.mode = kHorse_Waits;
  g_horse.world = d->horse_flags & 2 ? 0x40 : 0;
  g_horse.dir = d->horse_dir & 3;
  g_horse.x = d->horse_x, g_horse.y = d->horse_y;
}

void Horse_BeforeFrame(void) {
  if (!Horse_On())
    return;
  // The game loaded another save slot: she is where that save left her.
  if (g_horse_slot_gen != ModernSlot_Generation()) {
    g_horse_slot_gen = ModernSlot_Generation();
    Horse_FromSlot();
  }
}

void Horse_AfterFrame(void) {
  if (!Horse_On())
    return;
  // Without the Master Sword there is no horse. A slot file or a snapshot from before that
  // rule can hold one: she goes. In play (indoors or outdoors) the save is in RAM.
  if (g_horse.mode != kHorse_None && !Horse_Owned() && (main_module_index == 7 || main_module_index == 9))
    memset(&g_horse, 0, sizeof(g_horse));
  g_horse_step_shown = g_horse.step, g_horse_gallop_shown = g_horse_galloped;
  // Link's turn did not come in a leap (a scene holds him): the leap ends on its landing,
  // so that he never stays in the thing that she leaps.
  if (g_horse.leap && !g_horse_leaped && Horse_GameRuns()) {
    g_horse.leap = 1, Horse_LeapStep();
    g_horse.leap = 0;
  }
  if (g_horse.mode == kHorse_Ridden) {
    Horse_Ride();
    g_horse_galloped = g_horse.mode == kHorse_Ridden && (g_horse_gallops || g_horse_leaped);
  } else {
    g_horse.rise = IntMax(g_horse.rise - kHorse_RiseStep, 0);
    g_horse_galloped = false;  // Horse_Follow sets it
    Horse_OnFoot();
  }
  Horse_Breathe();
  g_horse_gallops = g_horse_leaped = false;
  Horse_FirstMeeting();
  ModernSlotData *d = ModernSlot_Data();
  d->horse_flags = (g_horse.mode != kHorse_None) | (g_horse.world ? 2 : 0);
  d->horse_dir = g_horse.dir;
  d->horse_x = g_horse.x, d->horse_y = g_horse.y;
}

// ---- The saved state

void Horse_GetState(uint8 *dst) {
  assert(sizeof(g_horse) == kHorse_StateBytes);
  memcpy(dst, &g_horse, kHorse_StateBytes);
}

void Horse_SetState(const uint8 *src) {
  memset(&g_horse, 0, sizeof(g_horse));
  if (!(g_wanted_zelda_features1 & kFeatures1_Horse))
    return;
  // The slot's file loads now, for the RAM of the snapshot. Without a saved state she is
  // where the slot's file has her.
  ModernSlot_Update();
  g_horse_slot_gen = ModernSlot_Generation();
  if (src == NULL) {
    Horse_FromSlot();
    return;
  }
  memcpy(&g_horse, src, kHorse_StateBytes);
  if (g_horse.mode > kHorse_Ridden || g_horse.rise > kHorse_RideHeight || g_horse.spent > kHorse_Breath ||
      g_horse.leap > kHorse_LeapFrames)
    memset(&g_horse, 0, sizeof(g_horse));
}

void Horse_Describe(char *buf, size_t size) {
  static const char *const kModes[4] = { "none", "waits", "follows", "ridden" };
  snprintf(buf, size, "%s world %x dir %d at %d,%d rise %d goal %d:%d,%d lost %d spent %d%s leap %d ground %02x", kModes[g_horse.mode & 3],
           g_horse.world, g_horse.dir, g_horse.x, g_horse.y, g_horse.rise, g_horse.has_goal,
           g_horse.goal_x, g_horse.goal_y, g_horse.lost, g_horse.spent, g_horse.tired ? " tired" : "", g_horse.leap,
           Horse_Outdoors() && Horse_GroundKnown(g_horse.x + 8, g_horse.y + 16) ? Overworld_GetTileAttributeAtLocation((g_horse.x + 8) >> 3, (g_horse.y + 16) & ~7) : 0);
}

// ---- Drawing

static bool Horse_Shows(void) {
  int mod = main_module_index;
  if (!Horse_On() || g_horse.mode == kHorse_None || !Horse_Outdoors() || g_horse.world != Horse_World())
    return false;
  if (mod == 14)
    mod = saved_module_for_menu;
  return (mod == 9 || mod == 15 || mod == 16) && g_zenv.ppu->mode == 1;
}

void Horse_ConfigurePpu(void) {
  Ppu *ppu = g_zenv.ppu;
  ppu->actorCount = 0;
  if (!Horse_Shows())
    return;
  Horse_PrepareArt();
  int phase = Horse_Phase(g_horse_step_shown), pose = Horse_GallopPose(g_horse_step_shown, g_horse_gallop_shown), view;
  int lift = Horse_Lift(g_horse_step_shown, g_horse_gallop_shown);
  bool hflip = false;
  if (g_horse.dir >= 2) {
    view = pose >= 0 ? kView_SideG0 + pose : phase == 1 ? kView_Side1 : phase == 3 ? kView_Side2 : kView_Side0;
    hflip = g_horse.dir == 2;
  } else {
    // From the front and from behind her frames are in the order of her body's rise:
    // the stand, a stride, her legs gathered.
    view = (g_horse.dir == 1 ? kView_Down0 : kView_Up0) + lift;
    hflip = (pose >= 0 ? pose : phase) == 3;
  }
  const HorseView *v = &g_horse_views[view];
  int seat_x2 = hflip ? 2 * v->w - v->seat_x2 : v->seat_x2;
  int x = (int16)(g_horse.x - BG2HOFS_copy2) + 8 - seat_x2 / 2;
  int ground_y = (int16)(g_horse.y - BG2VOFS_copy2) + 24 - kHorse_SeatAbove - v->seat_y + v->h;
  int y = ground_y - v->h - Horse_LeapHeight();
  // With Link in the saddle, the part above it draws behind him and the rest over him.
  // On foot, she draws over him when he is behind her.
  int split = g_horse.rise ? v->seat_y - lift : (int)link_y_coord < g_horse.y ? 0 : v->h;
  memcpy(ppu->actorCgram, g_horse_cgram[Horse_World() != 0], sizeof(ppu->actorCgram));
  for (int part = 0; part < 2; part++) {
    int row0 = part ? split : 0, row1 = part ? v->h : split;
    if (row0 >= row1)
      continue;
    PpuActor *a = &ppu->actors[ppu->actorCount++];
    a->x = x, a->y = y + row0;
    a->w = v->w, a->h = row1 - row0;
    a->prio = 2;
    a->hflip = hflip, a->front = part != 0;
    a->pixels = v->pixels + row0 * v->w;
  }
  // Her breath: a meter under her, while some of it is spent. It is red when she is out of
  // breath.
  if (g_horse.mode == kHorse_Ridden && g_horse.spent && !g_horse.leap) {
    static uint8 meter[kHorse_MeterW * kHorse_MeterH];
    uint8 edge = Horse_ArtColor(g_horse.tired ? 'r' : 'K'), full = Horse_ArtColor(g_horse.tired ? 'R' : 'Y'), none = Horse_ArtColor('d');
    int left = (kHorse_Breath - g_horse.spent) * (kHorse_MeterW - 2) / kHorse_Breath;
    for (int i = 0; i < kHorse_MeterW * kHorse_MeterH; i++) {
      int mx = i % kHorse_MeterW, my = i / kHorse_MeterW;
      bool rim = mx == 0 || mx == kHorse_MeterW - 1 || my == 0 || my == kHorse_MeterH - 1;
      meter[i] = rim ? edge : mx - 1 < left ? full : none;
    }
    PpuActor *a = &ppu->actors[ppu->actorCount++];
    a->x = (int16)(g_horse.x - BG2HOFS_copy2) + 8 - kHorse_MeterW / 2, a->y = ground_y + 1;
    a->w = kHorse_MeterW, a->h = kHorse_MeterH;
    a->prio = 2;
    a->hflip = false, a->front = true;
    a->pixels = meter;
  }
  // In a leap: her shadow on the ground. The last actor is under the others.
  if (Horse_LeapHeight()) {
    static uint8 shadow[kHorse_ShadowW * kHorse_ShadowH];
    for (int i = 0; i < kHorse_ShadowW * kHorse_ShadowH; i++) {
      // An oval: the rows from the middle one out are 0, 1 and 4 pixels shorter at each end.
      int sx = i % kHorse_ShadowW, off = abs(i / kHorse_ShadowW - kHorse_ShadowH / 2), cut = off * off;
      shadow[i] = sx < cut || sx >= kHorse_ShadowW - cut ? 0 : Horse_ArtColor('K');
    }
    PpuActor *a = &ppu->actors[ppu->actorCount++];
    a->x = (int16)(g_horse.x - BG2HOFS_copy2) + 8 - kHorse_ShadowW / 2, a->y = ground_y - kHorse_ShadowH;
    a->w = kHorse_ShadowW, a->h = kHorse_ShadowH;
    a->prio = 2;
    a->hflip = false, a->front = false;
    a->pixels = shadow;
  }
}

void Horse_DrawIcon(OverlayCtx *ctx, int x, int y) {
  for (int r = 0; r < 16; r++) {
    for (int c = 0; c < 16; c++) {
      uint8 color = Horse_ArtColor(kHorseArt_Icon[r][c]);
      if (color)
        Overlay_FillRect(ctx, x + c, y + r, 1, 1, kHorseArt_Colors[Horse_World() != 0][color - 1], 256);
    }
  }
}
