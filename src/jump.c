// Jump (key Jump): a short hop with A, when nothing in front of Link takes A. That is where
// the game tries the Pegasus Boots dash. The press hops at once, with the boots or without.
// With the boots, the wind-up of the dash runs in the air while A stays down: Link dashes
// when he lands, as long after the press as in the original game.
//
// The hop goes over enemies and low things, not over pits, water or ledges: in the air Link
// moves as he walks, with the same walls, ledges, water and pits, so the hop opens no way
// the game keeps shut. Ground enemies can't touch him while he is high enough. He keeps his
// facing and can't use the sword or an item in the air.
//
// The hop is Link's own state (kPlayerState_Jump) and uses the game's height fields
// (link_z_coord, link_actual_vel_z), so snapshots and replays keep it.
//
// The jump attack (key JumpAttack): B in the air swings the sword with the game's own sword
// code, and Link keeps moving. Its hits do double damage while he is in the air. The damage
// still goes through the game's damage code, so armor, codes such as a freeze or a bounce,
// and the enemies' hit timers stay as they are.
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "player.h"
#include "tile_detect.h"
#include "ancilla.h"
#include "misc.h"
#include "modern.h"

enum {
  kJump_Speed = 34,       // the speed up at the start, in 1/16 pixels a frame
  kJump_Gravity = 3,      // 1/16 pixels a frame, each frame: 24 frames, 13 pixels high
  kJump_ClearHeight = 4,  // pixels: from here up, ground enemies pass under Link
  kJump_MaxHeight = 32,   // pixels: higher than any hop, so the game reset the height
  kJump_DashWindup = 29,  // link_countdown_for_dash at the start of the dash's wind-up
  kJump_Boots = 4,        // link_ability_flags: Link can dash
  kJump_Pose = 3,         // the step of the walk that Link shows in the air
  kJump_SoundUp = 32,     // the sounds of a hop off a ledge
  kJump_SoundLand = 33,
  kJump_SwingDone = 9,    // button_b_frames at the end of a swing
  kDamage_Code = 249,     // kEnemyDamages from here up are codes, not amounts
};

// An A press that nothing took this frame. The hop starts at the end of the frame, after
// the sprites had their turn: a person Link talks to also reads A, after Link does.
static bool g_jump_wanted;

static bool Jump_On(void) {
  return (enhanced_features1 & kFeatures1_Jump) != 0;
}

bool Jump_InAir(void) {
  return link_player_handler_state == kPlayerState_Jump;
}

static bool Jump_CanStart(void) {
  return (main_module_index == 7 || main_module_index == 9) && submodule_index == 0 &&
      link_player_handler_state == kPlayerState_Ground && !link_auxiliary_state &&
      !link_incapacitated_timer && !link_state_bits && !link_grabbing_wall &&
      !link_item_in_hand && !link_position_mode && !link_pose_for_item &&
      !link_is_bunny_mirror && !link_is_in_deep_water && !player_near_pit_state &&
      !flag_is_link_immobilized && !link_unk_master_sword &&
      !(button_mask_b_y & 0x80);  // the sword is out: a swing or a spin attack charge
}

// Where Link can't hop, the press stays the game's: with the boots it dashes as always.
bool Jump_APressFoundNothing(void) {
  return g_jump_wanted = Jump_On() && Jump_CanStart();
}

static void Jump_Start(void) {
  link_player_handler_state = kPlayerState_Jump;
  link_z_coord = 0;
  link_subpixel_z = 0;
  link_actual_vel_z = kJump_Speed;
  link_animation_steps = kJump_Pose;
  draw_water_ripples_or_grass = 0;
  // With the boots, the dash winds up in the air while A stays down (LinkState_Jump).
  link_countdown_for_dash = (link_ability_flags & kJump_Boots) ? kJump_DashWindup : 0;
  Ancilla_Sfx2_Near(kJump_SoundUp);
}

void Jump_AfterFrame(void) {
  bool wanted = g_jump_wanted;
  g_jump_wanted = false;
  if (wanted && Jump_CanStart())
    Jump_Start();
}

bool Jump_AboveSprite(int k) {
  return Jump_InAir() && (int16)link_z_coord >= kJump_ClearHeight && sprite_z[k] < kJump_ClearHeight;
}

static bool Jump_AttackOn(void) {
  return (enhanced_features1 & kFeatures1_JumpAttack) != 0;
}

uint8 Jump_SwordDamage(uint8 dmg) {
  bool swinging = (button_mask_b_y & 0x80) && button_b_frames < kJump_SwingDone;
  if (!Jump_AttackOn() || !Jump_InAir() || !swinging || dmg == 0 || dmg >= kDamage_Code)
    return dmg;
  return dmg * 2 < kDamage_Code ? dmg * 2 : kDamage_Code - 1;
}

// Back on the ground: as at the end of a knockback. Then the dash, when |windup| frames of
// its wind-up are left.
static void Jump_Land(uint8 windup) {
  link_z_coord = 0xffff;
  link_actual_vel_z = 0xff;
  link_subpixel_z = 0;
  link_animation_steps = 0;
  link_direction = 0;
  Link_SplashUponLanding();
  TileDetect_MainHandler(0);
  if (tiledetect_deepwater & 1) {
    link_player_handler_state = kPlayerState_Swimming;
    Link_SetToDeepWater();
    Link_ResetSwordAndItemUsage();
    AncillaAdd_Splash(21, 0);
  } else if (tiledetect_thick_grass & 1) {
    Ancilla_Sfx2_Near(26);
  } else if (tiledetect_shallow_water & 1) {
    Ancilla_Sfx2_Near(28);
  } else {
    Ancilla_Sfx2_Near(kJump_SoundLand);
  }
  Player_TileDetectNearby();
  if ((tiledetect_pit_tile & 0xf) == 0xf) {
    link_player_handler_state = kPlayerState_FallingIntoHole;
    link_speed_setting = 4;
  }
  if (link_player_handler_state == kPlayerState_Ground)
    Vibration_Tick(0xe000, 4);  // a little heavier than the sword's
  if (windup && link_player_handler_state == kPlayerState_Ground) {
    Link_PerformDash();
    if (link_player_handler_state == kPlayerState_StartDash)
      link_countdown_for_dash = windup;
  }
}

void LinkState_Jump(void) {
  // The wind-up of the dash stays here, so that every way out of the hop leaves the game's
  // counter at 0. A snapshot of an older build can hold any value: that is no wind-up.
  uint8 windup = link_countdown_for_dash <= kJump_DashWindup ? link_countdown_for_dash : 0;
  link_countdown_for_dash = 0;
  // A hit in the air: the knockback takes over, as from the ground.
  if (link_auxiliary_state) {
    link_player_handler_state = kPlayerState_Ground;
    HandleLink_From1D();
    return;
  }
  // A door or an area load reset Link's height (to 0xffff or 0x00ff): the hop is over.
  if (link_z_coord > kJump_MaxHeight) {
    link_player_handler_state = kPlayerState_Ground;
    link_z_coord = 0xffff;
    link_actual_vel_z = 0xff;
    link_animation_steps = 0;
    return;
  }
  // The jump attack: B swings the sword as on the ground. The swing stops Link's walk, so
  // this comes before the steering, which keeps him moving.
  if (Jump_AttackOn() && sram_progress_indicator != 0)
    Link_HandleSwordCooldown();
  CacheCameraPropertiesIfOutdoors();
  // Steer with the d-pad as on the ground. Link keeps his facing.
  uint8 dir = joypad1H_last & kJoypadH_AnyDir;
  link_direction = dir;
  if (dir != link_direction_last) {
    link_direction_last = dir;
    link_subpixel_x = link_subpixel_y = 0;
    link_moving_against_diag_tile = 0;
  }
  draw_water_ripples_or_grass = 0;
  // The walk code puts Link on the ground, so keep his height around it.
  uint16 z = link_z_coord;
  uint8 vel_z = link_actual_vel_z, sub_z = link_subpixel_z;
  Link_HandleDiagonalCollision();
  Link_HandleVelocity();
  Link_HandleCardinalCollision();
  link_z_coord = z, link_actual_vel_z = vel_z, link_subpixel_z = sub_z;
  link_animation_steps = kJump_Pose;
  if (link_player_handler_state != kPlayerState_Jump) {
    // A ledge, deep water or a pit took Link, as it would on foot.
    link_z_coord = 0xffff;
    link_actual_vel_z = 0xff;
    return;
  }
  HandleIndoorCameraAndDoors();

  int height = (int16)link_z_coord * 256 + link_subpixel_z + (int8)link_actual_vel_z * 16;
  link_actual_vel_z -= kJump_Gravity;
  // The wind-up goes on while A stays down. It ends for good when A comes up.
  if (!(joypad1L_last & kJoypadL_A))
    windup = 0;
  else if (windup > 1)
    windup--;
  if (height <= 0 && (int8)link_actual_vel_z < 0) {
    Jump_Land(windup);
    return;
  }
  link_countdown_for_dash = windup;
  link_z_coord = height >> 8;
  link_subpixel_z = height;
}
