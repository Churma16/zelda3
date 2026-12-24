// Fast travel (key FastTravel). Once the flute calls the bird, the detailed world map shows
// the bird's eight drop points. With the map's cross on one, A closes the map and plays the
// flute: the bird comes, the bird map shows the chosen point for a moment, and the bird takes
// Link there. Only where the flute would call the bird: outdoors in the Light World.
//
// The trip is one RAM byte (fasttravel_state), so snapshots and replays keep it.
//
// The bird in the Dark World (key DarkWorldBird). The original flute calls no bird there. With
// the key the bird comes, its map shows the Dark World, and it flies to the same eight places
// of that world. A point opens when Link comes near it on foot, so the bird saves a walk and
// opens no place that Link could not reach. The open points are in the slot's sidecar file
// (ModernSlotData.bird_points).
#include <stdlib.h>
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "modern.h"
#include "assets.h"
#include "ancilla.h"
#include "misc.h"
#include "modern_slot.h"

enum {
  kFastTravel_Chosen = 0x40,  // a point was chosen on the map; the flute plays next frame
  kFastTravel_Called = 0x80,  // the bird was called; the bird map takes the point
  kFastTravel_FluteSfx = 19,
};

static const char *const kFastTravel_Names[2][kFastTravel_Points] = { {
  "Death Mountain", "Potion Shop", "Kakariko Village", "Link's House",
  "Eastern Palace", "Desert", "Great Swamp", "Lake Hylia",
}, {
  "Death Mountain", "Potion Shop", "Village of Outcasts", "Bomb Shop",
  "Palace of Darkness", "Misery Mire", "Swamp Palace", "Ice Lake",
} };

// The Dark World has the same shape as the Light World, and seven of the bird's places are
// free ground there too. The Kakariko place is under the gargoyle statue of the Village of
// Outcasts, so that point is 24 pixels lower. Its landing record is the game's own state
// after Link walks there from the Kakariko point (measured in the Light World).
enum {
  kDarkBird_VillagePoint = 2,
  kDarkBird_VillageLinkY = 0x7cf,
  kDarkBird_VillageScrollY = 0x771,
  kDarkBird_VillageCameraY = 0x7de,
  kDarkBird_VillageUnk1 = -1,
  kDarkBird_VillageMap16Src = 0xbb0,
  // Link opens a point when it is this near: about the SNES screen around him.
  kDarkBird_NearX = 128,
  kDarkBird_NearY = 112,
};

static bool FastTravel_On(void) {
  return (enhanced_features1 & kFeatures1_FastTravel) != 0;
}

static bool DarkBird_On(void) {
  return (enhanced_features1 & kFeatures1_DarkWorldBird) != 0;
}

// Link is outdoors in the Dark World (the special areas from 0x80 up count as the Light World,
// as for the flute).
static bool DarkBird_LinkIsThere(void) {
  return !player_is_indoors && (overworld_screen_index & 0xc0) == 0x40;
}

static bool FastTravel_BirdIsOut(void) {
  for (int i = 0; i < 5; i++)
    if (ancilla_type[i] == 0x27)
      return true;
  return false;
}

// Link has the bird and stands on the ground outdoors, in normal play, with no bird out.
static bool FastTravel_LinkReady(void) {
  return link_item_flute == 3 && main_module_index == 9 && !player_is_indoors &&
         link_player_handler_state == 0 && !FastTravel_BirdIsOut();
}

// The flute would call the bird now: Link stands on the ground outdoors, in normal play, and
// the flute calls the bird there (the Light World, or the Dark World with its bird).
bool FastTravel_CanCall(void) {
  return FastTravel_On() && FastTravel_LinkReady() &&
         (!(overworld_screen_index & 0x40) || DarkBird_CanFly());
}

// The Dark World map shows its points also when none is open yet, so the player sees where
// they are.
bool FastTravel_ShowsPoints(int world) {
  if (!FastTravel_On() || !FastTravel_LinkReady() || world != ((overworld_screen_index & 0x40) != 0))
    return false;
  return world == 0 || (DarkBird_On() && DarkBird_LinkIsThere());
}

// Where Link lands at point |k|, in world pixels, and its name.
void FastTravel_Point(int world, int k, int *x, int *y, const char **name) {
  *x = kBirdTravel_LinkXCoord[k] + 8;
  *y = (world && k == kDarkBird_VillagePoint ? kDarkBird_VillageLinkY : kBirdTravel_LinkYCoord[k]) + 12;
  *name = kFastTravel_Names[world][k];
}

bool FastTravel_PointOpen(int world, int k) {
  return world == 0 || (ModernSlot_Data()->bird_points >> k & 1);
}

void FastTravel_Choose(int k) {
  fasttravel_state = kFastTravel_Chosen | k;
}

void FastTravel_BeforeFrame(void) {
  uint8 s = fasttravel_state;
  if (!s)
    return;
  if (!FastTravel_On()) {
    fasttravel_state = 0;
  } else if (s & kFastTravel_Chosen) {
    // Play the flute, as Link's flute item does, then the bird comes.
    if (FastTravel_CanCall() && submodule_index == 0) {
      Ancilla_Sfx2_Near(kFastTravel_FluteSfx);
      AncillaAdd_Duck_take_off(0x27, 4);
      fasttravel_state = kFastTravel_Called | (s & 7);
    } else {
      fasttravel_state = 0;
    }
  } else if (main_module_index != 14 && !FastTravel_BirdIsOut()) {
    fasttravel_state = 0;  // the bird did not take Link
  }
}

// The bird map: the point chosen on the detailed map, or -1 when the player chooses.
int FastTravel_MenuPoint(void) {
  return FastTravel_On() && (fasttravel_state & kFastTravel_Called) ? fasttravel_state & 7 : -1;
}

void FastTravel_MenuDone(void) {
  fasttravel_state = 0;
}

// Once per frame of play: Link opens the Dark World points that he comes near.
void FastTravel_AfterFrame(void) {
  if (!DarkBird_On() || main_module_index != 9 || submodule_index != 0 || !DarkBird_LinkIsThere())
    return;
  ModernSlotData *d = ModernSlot_Data();
  for (int k = 0; k < kFastTravel_Points; k++) {
    int x, y;
    const char *name;
    FastTravel_Point(1, k, &x, &y, &name);
    if (abs(link_x_coord + 8 - x) < kDarkBird_NearX && abs(link_y_coord + 12 - y) < kDarkBird_NearY)
      d->bird_points |= 1 << k;
  }
}

bool DarkBird_CanFly(void) {
  return DarkBird_On() && ModernSlot_Data()->bird_points != 0;
}

bool DarkBird_Trip(void) {
  return DarkBird_On() && (overworld_screen_index & 0xc0) == 0x40;
}

bool DarkBird_MenuShows(int k) {
  return !DarkBird_Trip() || FastTravel_PointOpen(1, k);
}

int DarkBird_MenuStep(int k, int dir) {
  for (int i = 0; i < kFastTravel_Points && !DarkBird_MenuShows(k); i++)
    k = (k + dir) & 7;
  return k;
}

// Whether the landing record that loads next is for a trip in the Dark World. Set and used
// within one call of FluteMenu_LoadTransport, so it is no state of the game.
static bool g_dark_bird_lands;

void DarkBird_BeforeLanding(void) {
  g_dark_bird_lands = DarkBird_Trip();
}

// The area of the record is the Light World's: the same place of the Dark World has bit 6.
void DarkBird_Landing(int k) {
  bool dark = g_dark_bird_lands;
  g_dark_bird_lands = false;
  if (!dark || k >= kFastTravel_Points)
    return;
  overworld_area_index = overworld_screen_index = overworld_screen_index | 0x40;
  if (k == kDarkBird_VillagePoint) {
    link_y_coord = kDarkBird_VillageLinkY;
    BG1VOFS_copy2 = BG2VOFS_copy2 = BG1VOFS_copy = BG2VOFS_copy = kDarkBird_VillageScrollY;
    camera_y_coord_scroll_low = kDarkBird_VillageCameraY;
    camera_y_coord_scroll_hi = camera_y_coord_scroll_low - 2;
    overworld_unk1 = kDarkBird_VillageUnk1;
    overworld_unk1_neg = -overworld_unk1;
    map16_load_src_off = kDarkBird_VillageMap16Src;
    map16_load_var2 = (map16_load_src_off - 0x400 & 0xf80) >> 7;
    map16_load_dst_off = (map16_load_src_off - 0x10 & 0x3e) >> 1;
  }
}
