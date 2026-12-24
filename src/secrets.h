// Modern mode: the list of the game's secrets, read from its own tables (G-1 in
// docs/modern-tracker.md). The secret gem and the detailed map use it.
#ifndef ZELDA3_SECRETS_H_
#define ZELDA3_SECRETS_H_

#include "types.h"

// The groups that the player sees.
enum {
  kSecretGroup_HeartPiece,
  kSecretGroup_Chest,
  kSecretGroup_Hidden,  // hidden caves and holes
  kSecretGroup_PotKey,
  kSecretGroups,
};

enum {
  kSecretKind_HeartPiece,
  kSecretKind_Chest,
  kSecretKind_BigChest,
  kSecretKind_Hole,      // a hole under a bush or rock, or under a pot
  kSecretKind_Portal,    // a magic portal under a rock
  kSecretKind_Stairs,    // stairs under a heavy rock
  kSecretKind_BombWall,  // a bombable cave wall outdoors, a breakable wall indoors
  kSecretKind_PotKey,
};

typedef struct Secret {
  uint8 kind;
  uint8 group;
  uint8 indoors;
  uint8 index;  // chest index in the room, door slot, half of the room (heart pieces)
  uint16 where;  // the parent area outdoors, the room indoors
  uint16 pos;   // the game's position code (overworld and pot secrets), else 0
  uint16 x, y;  // the middle, in pixels: of the world outdoors (both worlds 0-4095), of the room indoors (0-511)
  // Where the detailed map counts it: its own place outdoors; indoors, the overworld door of its
  // dungeon or cave. World pixels of map_world (0 Light, 1 Dark; kSecrets_NoPlace if none).
  uint16 map_x, map_y;
  uint8 map_world;
  // The dungeon that the room is part of (cur_palace_index_x2 / 2, where the sewers count as
  // Hyrule Castle, 1), or kSecrets_NoDungeon outdoors and in caves and houses.
  uint8 dungeon;
} Secret;

enum { kSecrets_NoPlace = 0xff, kSecrets_NoDungeon = 0xff, kSecrets_Dungeons = 14 };

// The list is made on the first call, from ROM data and the room loader run on a copy of RAM.
int Secrets_Count(void);
// Whether a feature is on that keeps the list, so that it is complete.
bool Secrets_InUse(void);
const Secret *Secrets_Get(int i);
// From the save game, the live room state and the secrets recorded in the sidecar.
bool Secrets_IsFound(int i);
// The overworld door of a dungeon (1-13): false if it has none.
bool Secrets_DungeonDoor(int dungeon, uint16 *x, uint16 *y, uint8 *world);

// Secrets that the save game does not record. The game calls these when Link uncovers one.
void Secrets_OnOverworldReveal(int area, uint16 pos);
void Secrets_OnPotReveal(int room, uint16 pos);
// Called once per frame of play: records breakable walls opened in the current room.
void Secrets_Update(void);

// The secrets found that the save game does not record, one bit per secret (sidecar data).
enum { kSecrets_FoundBytes = 128 };
uint8 *Secrets_FoundBits(void);

#endif  // ZELDA3_SECRETS_H_
