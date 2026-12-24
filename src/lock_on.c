// Lock-on (key LockOn), with the rules of Ocarina of Time. L locks on to an enemy in the view
// that is at most kLockOn_Range from Link: the nearest of those he faces, or with none in
// front of him the nearest on any side. Link then keeps facing it while he moves: he circles
// it and backs away from it, and his sword swings at it. A marker shows the enemy.
//
// Two targeting types (key LockOnToggle). Hold: the lock lasts while L is down. Toggle: a
// press of L takes the lock, and the next press ends it. In both the lock also ends when its
// enemy dies, leaves the view or is farther than kLockOn_KeepRange, and when the game leaves
// player control. It never goes to another enemy by itself: let go, turn Link to the next
// enemy and press L again. (Ocarina points the camera; here Link's facing points.)
//
// The lock is one RAM byte (lockon_target: the enemy's sprite slot + 1, or 0), so snapshots
// and replays keep it. The marker is drawn by the overlay and changes nothing.
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "modern.h"
#include "sprite.h"
#include "snes/ppu.h"

enum {
  kLockOn_SoundLock = 32,  // the cursor tick of the item menu
  kLockOn_TurnMargin = 8,  // pixels: Link turns to the other axis only past this
  kLockOn_Range = 12 * 16,      // pixels: a new lock takes an enemy up to 12 tiles away
  kLockOn_KeepRange = 15 * 16,  // pixels: a lock ends when its enemy is farther than this
};

static bool LockOn_On(void) {
  return (enhanced_features1 & kFeatures1_LockOn) != 0;
}

static bool LockOn_InPlayerControl(void) {
  return (main_module_index == 7 || main_module_index == 9) && submodule_index == 0;
}

// The middle of sprite |k| on the ground, and of Link.
static int LockOn_SpriteX(int k) { return Sprite_GetX(k) + 8; }
static int LockOn_SpriteY(int k) { return Sprite_GetY(k) + 8; }
static int LockOn_LinkX(void) { return link_x_coord + 8; }
static int LockOn_LinkY(void) { return link_y_coord + 12; }

// The square of the distance from Link to sprite |k|.
static int LockOn_Distance(int k) {
  int dx = LockOn_SpriteX(k) - LockOn_LinkX(), dy = LockOn_SpriteY(k) - LockOn_LinkY();
  return dx * dx + dy * dy;
}

// A sprite that is alive, in the view and at most |range| pixels from Link.
static bool LockOn_InReach(int k, int range) {
  if (sprite_state[k] != 9)
    return false;
  int left, right, top, bottom;
  Screen_Range(&left, &right, &top, &bottom);
  int x = (int16)(LockOn_SpriteX(k) - BG2HOFS_copy2), y = (int16)(LockOn_SpriteY(k) - BG2VOFS_copy2);
  return x >= -left && x < 256 + right && y >= -top && y < 224 + bottom &&
      LockOn_Distance(k) <= range * range;
}

// A shot or a loose piece of an enemy, which the game also keeps as a sprite: arrows, spears,
// stones, fireballs, beams, bombs. The game gives most of them sprite_defl_bits bit 6, which
// the Zora (0x55) and the Pirogusu (0x94) have too. The rest share the type of the enemy they
// come from.
static bool LockOn_IsShot(int k) {
  switch (sprite_type[k]) {
  case 0x10: return true;                       // the small balloons of an Octoballoon
  case 0x4a: return sprite_C[k] != 0;           // a bomb, not the bomb guard
  case 0x55: case 0x94: return false;
  case 0x92: return sign8(sprite_C[k]);         // a piece of the Helmasaur King's mask
  case 0xa8: return sprite_A[k] != 0;           // a Zirro's bomb
  case 0xc9: return sprite_anim_clock[k] != 0;  // Ganon's trident and bats, not a Tektite
  case 0xce: return sprite_A[k] != 0;           // Blind's laser and loose heads
  case 0xcf: return sign8(sprite_ai_state[k]);  // a Swamola's ripples
  default: return (sprite_defl_bits[k] & 0x40) != 0;
  }
}

// An enemy Link can lock on to. It must be one the sword can hurt now (sprite_flags3 bit 6
// is clear). That leaves out every person and the traps. It must not be a drop (types from
// 0xD8 on) or a shot, and not one of the people and things the game draws with sprite_flags2
// bits 5 and 7 (the sweeping lady, the apple). Sprites the game does not count as enemies for
// a room (sprite_flags4 bit 6) count when they have a little health: Keese, Zoras and the
// yellow Stalfos, but not the anti-fairies, laser eyes and spike blocks.
static bool LockOn_IsEnemy(int k) {
  if (sprite_type[k] >= 0xD8 || (sprite_flags3[k] & 0x40) || (sprite_flags2[k] & 0xa0) == 0xa0 ||
      LockOn_IsShot(k))
    return false;
  return !(sprite_flags4[k] & 0x40) || (sprite_health[k] >= 1 && sprite_health[k] <= 16);
}

// Sprite |k| is in front of Link: at most 60 degrees to a side of the way he faces.
static bool LockOn_InFront(int k) {
  int dx = LockOn_SpriteX(k) - LockOn_LinkX(), dy = LockOn_SpriteY(k) - LockOn_LinkY();
  bool sideways = link_direction_facing >= 4;
  int ahead = sideways ? dx : dy, side = sideways ? dy : dx;
  if (!(link_direction_facing & 2))  // up or left
    ahead = -ahead;
  return ahead > 0 && side * side <= 3 * ahead * ahead;
}

// The enemy that a new lock takes, or -1.
static int LockOn_Pick(void) {
  int best = -1, best_d = 0;
  for (int k = 0; k < 16; k++) {
    if (!LockOn_InReach(k, kLockOn_Range) || !LockOn_IsEnemy(k))
      continue;
    // Every enemy in front of Link comes before every other one.
    int d = LockOn_Distance(k) + (LockOn_InFront(k) ? 0 : 1 << 16);
    if (best < 0 || d < best_d)
      best = k, best_d = d;
  }
  return best;
}

// The sprite slot of the enemy Link is locked on to, or -1.
static int LockOn_Target(void) {
  if (!LockOn_On() || !lockon_target || !LockOn_InPlayerControl())
    return -1;
  int k = (lockon_target - 1) & 15;
  return sprite_state[k] == 9 ? k : -1;
}

void LockOn_BeforeFrame(void) {
  if (!LockOn_On() || !LockOn_InPlayerControl()) {
    lockon_target = 0;
    return;
  }
  bool pressed = (filtered_joypad_L & kJoypadL_L) != 0;
  if (lockon_target) {
    int k = (lockon_target - 1) & 15;
    bool let_go = (enhanced_features1 & kFeatures1_LockOnToggle) ? pressed : !(joypad1L_last & kJoypadL_L);
    // The lock stays while the enemy can't be hurt for a moment (a boss after a hit). A shot
    // can take the slot of an enemy that is gone.
    if (let_go || !LockOn_InReach(k, kLockOn_KeepRange) || LockOn_IsShot(k))
      lockon_target = 0;
  } else if (pressed) {
    int k = LockOn_Pick();
    if (k >= 0)
      sound_effect_2 = kLockOn_SoundLock;
    lockon_target = k + 1;
  }
}

void LockOn_AfterFrame(void) {
  if (lockon_target && !LockOn_InPlayerControl())
    lockon_target = 0;
}

bool LockOn_Facing(uint8 *dir) {
  int k = LockOn_Target();
  if (k < 0 || link_player_handler_state != 0)
    return false;
  // The sword, an item in use and the dash keep the direction they started with. Link faced
  // the enemy when they started.
  if ((button_mask_b_y & 0x80) || link_cant_change_direction || link_item_in_hand ||
      link_position_mode || link_is_running)
    return false;
  int dx = LockOn_SpriteX(k) - LockOn_LinkX(), dy = LockOn_SpriteY(k) - LockOn_LinkY();
  int ax = abs(dx), ay = abs(dy);
  bool sideways = (link_direction_facing >= 4) ? ax + kLockOn_TurnMargin >= ay : ax > ay + kLockOn_TurnMargin;
  *dir = sideways ? (dx < 0 ? 4 : 6) : (dy < 0 ? 0 : 2);
  return true;
}

// The marker: four corners around the enemy that pulse in and out, and an arrow above it, in
// gold with a dark outline.
static void LockOn_Rect(OverlayCtx *ctx, int x, int y, int w, int h, bool outline) {
  if (outline)
    Overlay_FillRect(ctx, x - 1, y - 1, w + 2, h + 2, 0x302000, 256);
  else
    Overlay_FillRect(ctx, x, y, w, h, 0xffd848, 256);
}

void LockOn_Draw(OverlayCtx *ctx) {
  int k = LockOn_Target();
  if (k < 0)
    return;
  int cx, cy;
  Zoom_ScreenOrigin(&cx, &cy);
  cx += (int16)(LockOn_SpriteX(k) - BG2HOFS_copy2);
  cy += (int16)(LockOn_SpriteY(k) - BG2VOFS_copy2) - sprite_z[k];
  static const uint8 kPulse[4] = { 0, 1, 2, 1 };
  int r = 10 + kPulse[(frame_counter >> 3) & 3];
  int ay = cy - r - 8 + ((frame_counter >> 3) & 1);
  for (int outline = 1; outline >= 0; outline--) {
    for (int i = 0; i < 4; i++) {
      int x = (i & 1) ? cx + r : cx - r, y = (i & 2) ? cy + r : cy - r;
      LockOn_Rect(ctx, (i & 1) ? x - 3 : x, y, 4, 1, outline);  // the arm along x, inward
      LockOn_Rect(ctx, x, (i & 2) ? y - 3 : y, 1, 4, outline);  // the arm along y, inward
    }
    for (int j = 0; j < 4; j++)  // the arrow, pointing down: rows 7, 5, 3 and 1 wide
      LockOn_Rect(ctx, cx - 3 + j, ay + j, 7 - 2 * j, 1, outline);
  }
}
