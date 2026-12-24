// Modern mode: data of the modern features for each save slot (A7 in docs/modern-tracker.md).
// It goes in saves/modern-slot<N>.dat, next to the game's own save file, so the 3-slot SRAM
// format stays as it is. Nothing in it changes the game: it is for the map and the gem. The
// exceptions are bird_points, which says where the bird flies in the Dark World, and the
// horse's place.
#ifndef ZELDA3_MODERN_SLOT_H_
#define ZELDA3_MODERN_SLOT_H_

#include "types.h"

enum {
  kModernSlot_FogCells = 64,  // per side of a world: cells of 64 pixels
  kModernSlot_TrailPoints = 512,
  kModernSlot_Pins = 64,
  kModernSlot_NoteChars = 24,  // bytes per pin note, with the 0 at the end
};

// The map list's settings (M-6): what the maps hide, and which secrets they mark.
enum {
  kMapHide_Groups = 0x0f,  // bit g hides secret group g
  kMapHide_Fog = 0x10,
  kMapHide_Trail = 0x20,
  kMapHide_Pins = 0x40,
};
enum { kMapShow_All, kMapShow_Left, kMapShow_Found, kMapShow_Count };  // with MapAllSecrets

typedef struct ModernPin {
  uint16 x, y;  // world pixels
  uint8 world;  // 0 Light World, 1 Dark World
  uint8 used;
} ModernPin;

typedef struct ModernSlotData {
  uint8 visited[2][kModernSlot_FogCells * kModernSlot_FogCells / 8];  // fog: cells seen, per world
  uint16 trail_x[kModernSlot_TrailPoints], trail_y[kModernSlot_TrailPoints];
  uint8 trail_world[kModernSlot_TrailPoints];
  uint16 trail_head, trail_count;
  ModernPin pins[kModernSlot_Pins];
  // Fields from here on came after the first files: a shorter file loads with them 0.
  char notes[kModernSlot_Pins][kModernSlot_NoteChars];
  uint8 map_hide;
  uint8 map_show;
  uint8 bird_points;  // bit k: the bird's Dark World point k is open (key DarkWorldBird)
  // The horse (key Horse): bit 0 of horse_flags says that she has a place, bit 1 that it is
  // in the Dark World. The place is a position of Link's.
  uint8 horse_flags;
  uint16 horse_x, horse_y;
  uint8 horse_dir;
  uint8 earned_told;  // kEarned_* bits: the messages that Link has seen (src/earned.c)
} ModernSlotData;

ModernSlotData *ModernSlot_Data(void);

// Once per frame: loads the data of the slot in use when it changes.
void ModernSlot_Update(void);
// Counts the loads, so other code sees that the data is of another slot now.
uint32 ModernSlot_Generation(void);
// The game wrote its save file: write ours too.
void ModernSlot_Save(void);
// The file select screen erased, copied or started a slot.
void ModernSlot_Erase(int slot);
void ModernSlot_Copy(int from, int to);
// The zoom step that a map opens with: the last one that the player chose. It belongs to the
// screen, not to a slot, so it has a file of its own, which the save sync leaves alone.
enum { kMapZoom_World, kMapZoom_Dungeon, kMapZoom_Count };
int ModernSlot_MapZoom(int map);
void ModernSlot_SetMapZoom(int map, int step);
// The headless runner turns file access off, so each run starts the same.
void ModernSlot_SetFileAccess(bool on);

#endif  // ZELDA3_MODERN_SLOT_H_
