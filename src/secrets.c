// Modern mode: the list of the game's secrets (G-1 in docs/modern-tracker.md).
// Everything comes from the game's own tables. Positions inside rooms come from the
// room loader, run on a copy of RAM that is put back after.
#include <string.h>
#include "secrets.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "assets.h"
#include "dungeon.h"
#include "features.h"
#include "messaging.h"

enum {
  kSecrets_Max = 1024,
  kSecrets_Rooms = 0x128,
  kSprite_HeartPiece = 0xeb,
  kSprite_SmallKey = 0xe4,
};

static Secret g_secrets[kSecrets_Max];
static int g_secrets_count = -1;
static uint8 g_secrets_found[kSecrets_FoundBytes];
// Each secret's bit in g_secrets_found: its number in the list that also had the chests that
// no room has (g_secrets_no_chest counts them). Sidecar files have these numbers.
static uint16 g_secrets_bit[kSecrets_Max];
static int g_secrets_no_chest;
static uint8 g_secrets_room_keys[kSecrets_Rooms];  // key items per room: placed, dropped and in pots
static uint8 g_secrets_ram_copy[0x20000];
static struct { uint16 x, y; uint8 world; } g_secrets_doors[kSecrets_Dungeons];

bool Secrets_InUse(void) {
  return (enhanced_features1 & (kFeatures1_SecretDetector | kFeatures1_DetailedMap)) != 0;
}

static Secret *Secrets_Add(int kind, int group, bool indoors, int where, int x, int y) {
  if (g_secrets_count >= kSecrets_Max)
    return NULL;
  g_secrets_bit[g_secrets_count] = g_secrets_count + g_secrets_no_chest;
  Secret *s = &g_secrets[g_secrets_count++];
  memset(s, 0, sizeof(*s));
  s->kind = kind, s->group = group, s->indoors = indoors;
  s->where = where, s->x = x, s->y = y;
  return s;
}

static int AreaX0(int area) { return (area & 7) << 9; }
static int AreaY0(int area) { return ((area & 0x3f) >> 3) << 9; }

// Holes, portals, stairs and bombable walls under bushes, rocks and walls outdoors.
static void Secrets_AddOverworldHidden(void) {
  static const uint8 kKinds[4] = { kSecretKind_Hole, kSecretKind_Portal, kSecretKind_Stairs, kSecretKind_BombWall };
  for (int area = 0; area < 0x80; area++) {
    const uint8 *p = kOverworldSecrets + kOverworldSecrets_Offs[area];
    // Each part of a big area points at the list of the whole area.
    bool seen = false;
    for (int a = 0; a < area && !seen; a++)
      seen = kOverworldSecrets_Offs[a] == kOverworldSecrets_Offs[area];
    if (seen)
      continue;
    for (; WORD(p[0]) != 0xffff; p += 3) {
      uint16 pos = WORD(p[0]) & 0x7fff;
      uint8 data = p[2];
      if (data < 0x80 || data > 0x86 || (data & 1))
        continue;
      Secret *s = Secrets_Add(kKinds[(data - 0x80) >> 1], kSecretGroup_Hidden, false, area,
                              AreaX0(area) + ((pos & 0x7f) >> 1) * 16 + 8, AreaY0(area) + (pos >> 7) * 16 + 8);
      if (s)
        s->pos = pos;
    }
  }
}

// Heart pieces on the ground outdoors. The sprite lists change with the game's progress, so
// all three are read.
static void Secrets_AddOverworldHeartPieces(void) {
  int first = g_secrets_count;
  for (int stage = 0; stage < 3; stage++) {
    for (int area = 0; area < 0x90; area++) {
      const uint8 *p = kOverworldSprites + kOverworldSpriteOffs[area + stage * 144];
      for (; p[0] != 0xff; p += 3) {
        if (p[2] != kSprite_HeartPiece)
          continue;
        int x = AreaX0(area) + p[1] * 16 + 8, y = AreaY0(area) + p[0] * 16 + 8;
        bool dup = false;
        for (int i = first; i < g_secrets_count && !dup; i++)
          dup = g_secrets[i].where == area && g_secrets[i].x == x && g_secrets[i].y == y;
        if (!dup)
          Secrets_Add(kSecretKind_HeartPiece, kSecretGroup_HeartPiece, false, area, x, y);
      }
    }
  }
}

// Heart pieces on the floor of rooms, and the small keys that the room's sprites hold.
static void Secrets_AddRoomSprites(int room) {
  const uint8 *p = kDungeonSprites + kDungeonSpriteOffs[room] + 1;
  for (; p[0] != 0xff; p += 3) {
    if (p[2] == kSprite_SmallKey) {
      if (p[0] != 0xfd)
        g_secrets_room_keys[room]++;  // a key on the floor, or one that the sprite before drops
    } else if ((p[1] & 0xe0) == 0xe0) {
      continue;  // an overlord
    } else if (p[2] == kSprite_HeartPiece) {
      int x = p[1] & 0x1f, y = p[0] & 0x1f;
      Secret *s = Secrets_Add(kSecretKind_HeartPiece, kSecretGroup_HeartPiece, true, room, x * 16 + 8, y * 16 + 8);
      if (s)
        s->index = x >= 16;  // the game keeps one flag per half of the room
    }
  }
}

// Keys and holes under pots.
static void Secrets_AddPots(int room) {
  const uint8 *p = kDungeonSecrets + WORD(kDungeonSecrets[room * 2]);
  for (; WORD(p[0]) != 0xffff; p += 3) {
    uint16 pos = WORD(p[0]);
    uint8 data = p[2];
    int tile = pos >> 1, kind;
    if (data == 8)
      kind = kSecretKind_PotKey, g_secrets_room_keys[room]++;
    else if (data >= 0x80 && data != 0x88)
      kind = kSecretKind_Hole;
    else
      continue;
    Secret *s = Secrets_Add(kind, kind == kSecretKind_PotKey ? kSecretGroup_PotKey : kSecretGroup_Hidden,
                            true, room, (tile & 63) * 8 + 8, (tile >> 6 & 63) * 8 + 8);
    if (s)
      s->pos = pos;
  }
}

// Chests and breakable walls: their positions come from the room's objects and doors, so the
// room loader runs on a copy of RAM. The room's save flags are cleared first, so every door
// loads as it was made. The block and torch tables get their new-game values: before a game is
// loaded they are still zero, and the loader would read past the end of the torch table.
// The chest table has 6 entries for chests that no room has (rooms 0x05, 0x16, 0x5B, and a
// second one in 0x7E and 0xB3): the list takes only the chests that the loader made.
static void Secrets_AddRoomObjects(int room) {
  const uint8 *chests = kDungeonRoomChests;
  uint8 big[6];
  int nchests = 0;
  for (int i = 0; i + 3 <= (int)kDungeonRoomChests_SIZE; i += 3) {
    uint16 w = WORD(chests[i]);
    if ((w & 0x7fff) == room && nchests < 6)
      big[nchests++] = (w & 0x8000) != 0;
  }
  const uint16 *doors = GetRoomDoorInfo(room);
  bool breakable = false;
  for (int i = 0; doors[i] != 0xffff && !breakable; i++) {
    int t = (doors[i] >> 8) & 0xfe;
    breakable = t == kDoorType_BreakableWall || t == 0x2a || t == 0x2e || t == kDoorType_LgExplosion;
  }
  if (nchests == 0 && !breakable)
    return;

  memcpy(g_secrets_ram_copy, g_ram, sizeof(g_secrets_ram_copy));
  memcpy(movable_block_datas, kMovableBlockDataInit, kMovableBlockDataInit_SIZE);
  memcpy(dung_torch_data, kTorchDataInit, kTorchDataInit_SIZE);
  dungeon_room_index = room;
  save_dung_info[room] = 0;
  Dungeon_LoadRoom();
  uint16 locs[6], door_addr[16];
  uint8 door_type[16];
  int ndoors = IntMin(dung_cur_door_idx >> 1, 16);
  int made = IntMin(nchests, dung_num_chests_x2 >> 1);
  memcpy(locs, dung_chest_locations, sizeof(locs));
  for (int j = 0; j < ndoors; j++)
    door_addr[j] = dung_door_tilemap_address[j], door_type[j] = door_type_and_slot[j] & 0xfe;
  memcpy(g_ram, g_secrets_ram_copy, sizeof(g_secrets_ram_copy));

  for (int k = 0; k < made; k++) {
    int tile = (locs[k] & 0x7fff) >> 1 & 0xfff;
    Secret *s = Secrets_Add(big[k] ? kSecretKind_BigChest : kSecretKind_Chest, kSecretGroup_Chest, true, room,
                            (tile & 63) * 8 + (big[k] ? 16 : 8), (tile >> 6) * 8 + (big[k] ? 12 : 8));
    if (s)
      s->index = k;
  }
  g_secrets_no_chest += nchests - made;
  for (int j = 0; j < ndoors; j++) {
    int t = door_type[j];
    if (t != kDoorType_BreakableWall && t != 0x2a && t != 0x2e && t != kDoorType_LgExplosion)
      continue;
    int tile = (door_addr[j] & 0x1fff) >> 1;
    Secret *s = Secrets_Add(kSecretKind_BombWall, kSecretGroup_Hidden, true, room,
                            (tile & 63) * 8 + 16, (tile >> 6) * 8 + 16);
    if (s)
      s->index = j;
  }
}

// ---- Places on the detailed map

typedef struct SecretsPlace {
  uint16 x, y;  // world pixels
  uint8 world;  // kSecrets_NoPlace: not known yet
} SecretsPlace;

static void Secrets_SetPlace(SecretsPlace *p, int area, uint16 pos) {
  if (p->world != kSecrets_NoPlace || area >= 0x80)
    return;
  p->x = AreaX0(area) + ((pos & 0x7f) >> 1) * 16 + 8;
  p->y = AreaY0(area) + (pos >> 7) * 16 + 8;
  p->world = area >> 6;
}

// The overworld door of each room: the doors and holes that lead in, then the main door of the
// room's dungeon, then the rooms that stairs and holes join.
static void Secrets_PlaceRooms(SecretsPlace *room, SecretsPlace *palace) {
  memset(room, kSecrets_NoPlace, sizeof(SecretsPlace) * kSecrets_Rooms);
  memset(palace, kSecrets_NoPlace, sizeof(SecretsPlace) * 16);
  for (int i = 0; i < (int)(kOverworld_Entrance_Pos_SIZE / 2); i++) {
    int e = kOverworld_Entrance_Id[i], r = kEntranceData_rooms[e], p = (uint8)kEntranceData_palace[e];
    if (r < kSecrets_Rooms)
      Secrets_SetPlace(&room[r], kOverworld_Entrance_Area[i], kOverworld_Entrance_Pos[i]);
    if (p < 32)
      Secrets_SetPlace(&palace[p >> 1], kOverworld_Entrance_Area[i], kOverworld_Entrance_Pos[i]);
  }
  for (int i = 0; i < (int)(kFallHole_Pos_SIZE / 2); i++) {
    int r = kEntranceData_rooms[kFallHole_Entrances[i]];
    if (r < kSecrets_Rooms)
      Secrets_SetPlace(&room[r], kFallHole_Area[i], kFallHole_Pos[i]);
  }
  for (int p = 0; p < 14; p++) {
    MemBlk layout = kDungMap_FloorLayout(p);
    for (int i = 0; i < (int)layout.size && palace[p].world != kSecrets_NoPlace; i++) {
      int r = layout.ptr[i];
      if (r != 0x0f && room[r].world == kSecrets_NoPlace)
        room[r] = palace[p];
    }
  }
  for (bool changed = true; changed; ) {
    changed = false;
    for (int r = 0; r < kSecrets_Rooms; r++) {
      const uint8 *hdr = GetRoomHeaderPtr(r);
      for (int k = 9; k <= 13; k++) {
        int d = (r & 0x100) | hdr[k];
        if (d >= kSecrets_Rooms || d == r || (room[r].world == kSecrets_NoPlace) == (room[d].world == kSecrets_NoPlace))
          continue;
        if (room[r].world == kSecrets_NoPlace)
          room[r] = room[d];
        else
          room[d] = room[r];
        changed = true;
      }
    }
  }
}

// The dungeon of a room: the dungeon whose map has it, else the dungeon whose main door the
// room's place is.
static int Secrets_DungeonOfRoom(int room, const SecretsPlace *place, const SecretsPlace *palace) {
  int shown = DungeonMap_RoomOnMap(room);
  for (int p = 0; p < kSecrets_Dungeons; p++) {
    MemBlk layout = kDungMap_FloorLayout(p);
    for (int i = 0; i < (int)layout.size; i++)
      if (layout.ptr[i] == shown)
        return p ? p : 1;
  }
  for (int p = 0; p < kSecrets_Dungeons; p++)
    if (place->world != kSecrets_NoPlace && !memcmp(place, &palace[p], sizeof(*place)))
      return p ? p : 1;
  return kSecrets_NoDungeon;
}

static void Secrets_PlaceOnMap(void) {
  static SecretsPlace room[kSecrets_Rooms];
  SecretsPlace palace[16];
  Secrets_PlaceRooms(room, palace);
  for (int p = 0; p < kSecrets_Dungeons; p++)
    g_secrets_doors[p].x = palace[p].x, g_secrets_doors[p].y = palace[p].y, g_secrets_doors[p].world = palace[p].world;
  for (int i = 0; i < g_secrets_count; i++) {
    Secret *s = &g_secrets[i];
    SecretsPlace p;
    if (!s->indoors && s->where < 0x80) {
      p.x = s->x, p.y = s->y, p.world = s->where >> 6;
    } else if (!s->indoors) {
      // Zora's area (0x81) opens from the top of the waterfall's area (0x0f).
      p.x = AreaX0(0x0f) + 256, p.y = AreaY0(0x0f) + 40, p.world = 0;
    } else {
      p = room[s->where];
    }
    s->map_x = p.x, s->map_y = p.y, s->map_world = p.world;
    s->dungeon = s->indoors ? Secrets_DungeonOfRoom(s->where, &room[s->where], palace) : kSecrets_NoDungeon;
  }
}

static void Secrets_Build(void) {
  g_secrets_count = g_secrets_no_chest = 0;
  memset(g_secrets_room_keys, 0, sizeof(g_secrets_room_keys));
  Secrets_AddOverworldHeartPieces();
  Secrets_AddOverworldHidden();
  for (int room = 0; room < kSecrets_Rooms; room++) {
    Secrets_AddRoomSprites(room);
    Secrets_AddPots(room);
    Secrets_AddRoomObjects(room);
  }
  Secrets_PlaceOnMap();
}

int Secrets_Count(void) {
  if (g_secrets_count < 0) {
    // The scan loads each room on a copy of RAM, and the room loader needs a game's RAM. At the
    // title, the file screens (modules 0 to 5) and the attract demo (20) some chests load
    // without a place, and in the credits (26) the loader makes no chest. Count none there,
    // and make the list once a game runs.
    if (main_module_index <= 5 || main_module_index == 20 || main_module_index == 26)
      return 0;
    Secrets_Build();
  }
  return g_secrets_count;
}

const Secret *Secrets_Get(int i) {
  return &g_secrets[i];
}

bool Secrets_DungeonDoor(int dungeon, uint16 *x, uint16 *y, uint8 *world) {
  Secrets_Count();  // makes the list and the doors on the first call in a game
  if (g_secrets_count < 0 || dungeon < 0 || dungeon >= kSecrets_Dungeons ||
      g_secrets_doors[dungeon].world == kSecrets_NoPlace)
    return false;
  *x = g_secrets_doors[dungeon].x, *y = g_secrets_doors[dungeon].y, *world = g_secrets_doors[dungeon].world;
  return true;
}

uint8 *Secrets_FoundBits(void) {
  return g_secrets_found;
}

static bool Secrets_Recorded(int i) {
  i = g_secrets_bit[i];
  return (g_secrets_found[i >> 3] >> (i & 7) & 1) != 0;
}

static void Secrets_Record(int i) {
  i = g_secrets_bit[i];
  if (i < kSecrets_FoundBytes * 8)
    g_secrets_found[i >> 3] |= 1 << (i & 7);
}

// The room's flags in the save game's format. The current room keeps its flags in other
// variables until Link leaves it.
static uint16 Secrets_RoomFlags(int room) {
  uint16 f = save_dung_info[room];
  if (player_is_indoors && room == dungeon_room_index)
    f = (f & 0xf) | (dung_savegame_state_bits >> 4 & 0xff0) | (dung_door_opened & 0xf000);
  return f;
}

static int PopCount(uint32 v) {
  int n = 0;
  for (; v; v &= v - 1)
    n++;
  return n;
}

bool Secrets_IsFound(int i) {
  const Secret *s = &g_secrets[i];
  if (Secrets_Recorded(i))
    return true;
  if (!s->indoors) {
    uint8 f = save_ow_event_info[s->where];
    switch (s->kind) {
    case kSecretKind_HeartPiece: return (f & 0x40) != 0;
    case kSecretKind_Stairs: return (f & 0x20) != 0;
    case kSecretKind_BombWall: return (f & 0x02) != 0;
    default: return false;  // holes and portals: only what the sidecar recorded
    }
  }
  uint16 f = Secrets_RoomFlags(s->where);
  switch (s->kind) {
  case kSecretKind_HeartPiece: return (f & (s->index ? 0x200 : 0x400)) != 0;
  case kSecretKind_Chest:
  case kSecretKind_BigChest: return (f & (0x10 << s->index)) != 0;
  case kSecretKind_BombWall: return s->index < 4 && (f & (0x8000 >> s->index)) != 0;
  case kSecretKind_PotKey:
    // The game keeps two key flags per room, in the order the keys were taken. So a key
    // under a pot counts as found when the room has no key left to take.
    return PopCount(f & 0x600) >= IntMin(g_secrets_room_keys[s->where], 2);
  default: return false;
  }
}

void Secrets_OnOverworldReveal(int area, uint16 pos) {
  if (!Secrets_InUse())
    return;
  Secrets_Count();
  for (int i = 0; i < g_secrets_count; i++) {
    const Secret *s = &g_secrets[i];
    if (!s->indoors && s->where == area && s->pos == (pos & 0x7fff) && s->group == kSecretGroup_Hidden)
      Secrets_Record(i);
  }
}

void Secrets_OnPotReveal(int room, uint16 pos) {
  if (!Secrets_InUse())
    return;
  Secrets_Count();
  for (int i = 0; i < g_secrets_count; i++) {
    const Secret *s = &g_secrets[i];
    if (s->indoors && s->where == room && s->pos == pos && s->kind == kSecretKind_Hole)
      Secrets_Record(i);
  }
}

void Secrets_Update(void) {
  if (!Secrets_InUse())
    return;
  Secrets_Count();
  if (!player_is_indoors || main_module_index != 7)
    return;
  for (int i = 0; i < g_secrets_count; i++) {
    const Secret *s = &g_secrets[i];
    if (s->indoors && s->kind == kSecretKind_BombWall && s->where == dungeon_room_index &&
        (dung_door_opened & kUpperBitmasks[s->index & 15]))
      Secrets_Record(i);
  }
}
