// Controller vibration (key ControllerVibration). After the game code of each frame it reads
// what happened in the game, and gives the platform code one pulse to play: a strength for
// the heavy motor, one for the light motor, and a length. It only reads RAM, so the game
// plays the same with it on or off.
//
// What makes a pulse:
// - Link loses health: stronger with more damage.
// - A sword swing, an arrow shot, a caught boomerang and the landing after a jump or a hop
//   off a ledge: a tick (Vibration_Tick).
// - The spin attack: a tick at the release of the button, then a soft pulse until the
//   sword stops.
// - A hammer blow, an explosion, a boulder that lands near Link, and a shutter door that
//   closes (with the other heavy thuds that use its sound).
// - Each frame in which the game shakes the screen: quakes, a dash into a wall, moving
//   walls, bosses.
// The game's sounds mark most of these. A sound that other things use too counts only with
// Link's own state beside it. The secret gem starts its own pulses (Vibration_Pulse).
#include "zelda_rtl.h"
#include "variables.h"
#include "modern.h"
#include "sprite.h"
#include "player.h"

enum {
  // Sounds of the game: the low six bits of sound_effect_1 and sound_effect_2.
  kSfx2_SwordFirst = 1, kSfx2_SwordLast = 4,
  kSfx2_Arrow = 7,
  kSfx2_Thud = 11,       // a boulder lands (and a bomb is put down)
  kSfx2_Explosion = 12,
  kSfx2_Hammer = 16,
  kSfx3_HeavyDoor = 22,  // a shutter door closes, the Skull Woods door, an Armos Knight
  kAncilla_Arrow = 9,
  kArrow_NewTimer = 7,   // ancilla_item_to_link of an arrow in its first two frames
  kSprite_Boulder = 0xc2,
  kBoulder_Range = 256,  // pixels, |dx| + |dy|
  kHop_First = 11, kHop_Last = 14,  // Link's states in a hop off a ledge
};

static bool g_vib_on;
static struct { uint16 low, high; uint8 frames; bool fresh; } g_vib;
static int g_vib_health = -1;  // Link's health after the last frame of play, or -1
static uint8 g_vib_spin;       // the frames of Link's spin attack so far, up to 4
static uint8 g_vib_state;      // Link's state after the last frame of play
static uint32 g_vib_shake;     // the offset of the shaking screen after the last frame

void Vibration_Setup(bool on) {
  g_vib_on = on;
}

void Vibration_Pulse(uint16 low, uint16 high, int frames) {
  // A pulse that still runs gives way to a stronger one, or when it is nearly over.
  if (!g_vib_on || g_vib.frames > frames / 2 && low + high / 2 <= g_vib.low + g_vib.high / 2)
    return;
  g_vib.low = low, g_vib.high = high, g_vib.frames = frames, g_vib.fresh = true;
}

// A short tick. It is strong and on both motors: a motor needs a moment to start, and on the
// iPad the light motor alone, at a third of its strength, stayed still. For the same reason
// 2 frames is the shortest one to use. It does not cut off a longer pulse.
void Vibration_Tick(uint16 strength, int frames) {
  if (g_vib.frames <= 4)
    Vibration_Pulse(strength, strength, frames);
}

bool Vibration_Take(uint16 *low, uint16 *high, uint32 *ms) {
  if (!g_vib.fresh)
    return false;
  g_vib.fresh = false;
  *low = g_vib.low, *high = g_vib.high, *ms = g_vib.frames * 1000 / 60;
  return true;
}

void Vibration_AfterFrame(void) {
  if (g_vib.frames && !g_vib.fresh)  // a fresh pulse (the gem's, of this frame) has not started
    g_vib.frames--;
  if (!g_vib_on)
    return;
  uint8 sfx2 = sound_effect_1 & 0x3f, sfx3 = sound_effect_2 & 0x3f;

  // A hit: half a heart is 4 of health.
  int health = (main_module_index == 7 || main_module_index == 9) ? link_health_current : -1;
  if (health >= 0 && g_vib_health > health)
    Vibration_Pulse(IntMin(0x8000 + (g_vib_health - health) * 0x800, 0xffff), 0x8000, 14);
  g_vib_health = health;

  // (The spin after a boss is over plays in other modules, and makes no pulse.)
  if (health >= 0) {
    // The soft pulse is too weak to start the motors, so the tick does that.
    g_vib_spin = link_player_handler_state == kPlayerState_SpinAttacking ? IntMin(g_vib_spin + 1, 4) : 0;
    if (g_vib_spin == 1)
      Vibration_Pulse(0xc000, 0xc000, 3);
    if (g_vib_spin == 3)
      Vibration_Pulse(0x5000, 0x6000, 25);

    // A hop of the game's own ends on the ground. (State 6 is a hop off a ledge to the north
    // or in a dungeon, and a hop out of the water.) Jump_Land does this for the jump.
    uint8 state = link_player_handler_state;
    if ((g_vib_state >= kHop_First && g_vib_state <= kHop_Last || g_vib_state == kPlayerState_RecoilOther) &&
        (state == kPlayerState_Ground || state == kPlayerState_PermaBunny || state == kPlayerState_TempBunny))
      Vibration_Tick(0xe000, 4);
    g_vib_state = state;
  }

  if (sfx2 >= kSfx2_SwordFirst && sfx2 <= kSfx2_SwordLast && (button_mask_b_y & 0x80) && !button_b_frames)
    Vibration_Tick(0xc000, 3);
  if (sfx2 == kSfx2_Arrow) {
    for (int k = 0; k < 10; k++)
      if (ancilla_type[k] == kAncilla_Arrow && ancilla_item_to_link[k] >= kArrow_NewTimer)
        Vibration_Tick(0xffff, 2);
  }
  if (sfx2 == kSfx2_Hammer)
    Vibration_Pulse(0x9000, 0x3000, 6);
  if (sfx2 == kSfx2_Explosion)
    Vibration_Pulse(0xe000, 0x8000, 18);
  if (sfx2 == kSfx2_Thud) {
    // The boulder that landed is the one on the ground. Nearer is stronger.
    for (int k = 0; k < 16; k++) {
      int d = abs((int16)(Sprite_GetX(k) - link_x_coord)) + abs((int16)(Sprite_GetY(k) - link_y_coord));
      if (sprite_type[k] == kSprite_Boulder && sprite_state[k] == 9 && !sprite_z[k] && d < kBoulder_Range)
        Vibration_Pulse(0xa000 - d * 0x70, 0, 6);
    }
  }
  if (sfx3 == kSfx3_HeavyDoor)
    Vibration_Pulse(0xc000, 0x4000, 10);
  // Every shake flips the offset each frame. An offset that stands still is no shake: the
  // game leaves one behind when the last Armos Knight dies as it lands.
  uint32 shake = bg1_x_offset | bg1_y_offset << 16;
  if (shake && g_vib_shake && shake != g_vib_shake)
    Vibration_Pulse(0x7000, 0x2000, 8);
  g_vib_shake = shake;
}
