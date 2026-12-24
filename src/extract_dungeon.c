// The asset extractor: dungeon rooms, entrances and dungeon sprites.
// Ports the round trip of extract_resources.print_room (ROM to yaml) and
// compile_resources.print_dungeon_rooms / print_dungeon_sprites (yaml to assets).
// Where the round trip drops bits, the comments say which.
#include "extract.h"
#include <string.h>

enum {
  kNumRooms = 320,
  kNumEntrances = 133,
  kNumStartingPoints = 7,
};

// One object layer (decode_room_objects, then print_layer). Objects are copied as they
// are. A door keeps its type, position and direction (bits 2-3 of its first byte drop).
// Layers 1 and 2 keep their door list only when it has doors; layer 3 always has one.
// Returns the address after the layer and sets *door_offset to where the doors start.
static uint32 CopyLayer(ByteArray *data, uint32 p, bool always_doors, bool allow_doors,
                        size_t *door_offset) {
  bool has_doors = false;
  for (;;) {
    uint8 p0 = Rom_Byte(p), p1 = Rom_Byte(p + 1);
    uint16 a = p0 | p1 << 8;
    if (a == 0xffff || a == 0xfff0) {
      p += 2;
      has_doors = (a == 0xfff0);
      break;
    }
    Bytes_Append(data, Rom_Ptr(p, 3), 3);
    p += 3;
  }
  ByteArray doors = { 0 };
  if (has_doors) {
    for (;;) {
      uint8 b0 = Rom_Byte(p), b1 = Rom_Byte(p + 1);
      p += 2;
      if ((b0 | b1 << 8) == 0xffff)
        break;
      ByteArray_AppendByte(&doors, b0 & 0xf3);
      ByteArray_AppendByte(&doors, b1);
    }
  }
  if (has_doors && !allow_doors)
    ByteArray_AppendByte(data, 0), ByteArray_AppendByte(data, 0);  // never in the US ROM
  if (always_doors || doors.size) {
    ByteArray_AppendByte(data, 0xf0);
    ByteArray_AppendByte(data, 0xff);
    if (door_offset)
      *door_offset = data->size;
    Bytes_Append(data, doors.data, doors.size);
  }
  ByteArray_AppendByte(data, 0xff);
  ByteArray_AppendByte(data, 0xff);
  Bytes_Free(&doors);
  return p;
}

// append_scan_bytes: appends little to big, reusing the longest end of big that
// matches the start of little. Returns where little starts.
static size_t AppendScanBytes(ByteArray *big, const uint8 *little, size_t n) {
  for (size_t k = n; k > 0; k--) {
    if (k <= big->size && memcmp(big->data + big->size - k, little, k) == 0) {
      size_t offset = big->size - k;
      Bytes_Append(big, little + k, n - k);
      return offset;
    }
  }
  size_t offset = big->size;
  Bytes_Append(big, little, n);
  return offset;
}

// The 14-byte room header, from the yaml fields.
static void GetRoomHeader(int room, uint8 out[14]) {
  uint32 p = 0x40000 | Rom_Word(0x4f502 + room * 2);
  if (p == 0x4ffef)
    p = 0x82edc5;  // as the Python tool: a place with zeros
  for (int i = 0; i < 14; i++)
    out[i] = Rom_Byte(p + i);
  out[0] &= ~2;  // bg2, collision and lights out; bit 1 is not kept
  // kTagNames has "Crash" at 30 and 31, so the name maps back to 31.
  for (int i = 5; i <= 6; i++)
    if (out[i] == 30)
      out[i] = 31;
  out[8] &= 3;  // only stair 3's layer
}

static bool PitsHurtPlayer(int room) {
  for (int i = 0; i < 57; i++)
    if (Rom_Word(0x80990c + i * 2) == room)
      return true;
  return false;
}

static void AddWordsAsset(const char *name, const uint16 *w, int n) {
  Asset_AddWords(name, w, n);
}

// get_entrance_info + print_entrance_info, for the entrances (set 0) or the starting
// points (set 1). Each field goes through yaml and back, so this keeps what survives.
static void Extract_EntranceInfo(int set, int count, const char *const names[]) {
  // [field][set]
  static const uint32 kRoom[2] = { 0x82c813, 0x82db6e };
  static const uint32 kRelCoords[2] = { 0x82c91d, 0x82db7c };
  static const uint32 kScrollX[2] = { 0x82cd45, 0x82dbb4 }, kScrollY[2] = { 0x82ce4f, 0x82dbc2 };
  static const uint32 kPlayerX[2] = { 0x82d063, 0x82dbde }, kPlayerY[2] = { 0x82cf59, 0x82dbd0 };
  static const uint32 kCameraX[2] = { 0x82d277, 0x82dbfa }, kCameraY[2] = { 0x82d16d, 0x82dbec };
  static const uint32 kBlockset[2] = { 0x82d381, 0x82dc08 }, kFloor[2] = { 0x82d406, 0x82dc0f };
  static const uint32 kPalace[2] = { 0x82d48b, 0x82dc16 }, kPlane[2] = { 0x82d595, 0x82dc1d };
  static const uint32 kQuad1[2] = { 0x82d61a, 0x82dc24 }, kQuad2[2] = { 0x82d69f, 0x82dc2b };
  static const uint32 kExitDoor[2] = { 0x82d724, 0x82dc32 }, kMusic[2] = { 0x82d82e, 0x82dc4e };
  uint16 w[kNumEntrances];
  uint8 b[kNumEntrances * 8];
  int k = 0;
#define WORDS(addr) for (int i = 0; i < count; i++) w[i] = Rom_Word(addr[set] + i * 2); \
  AddWordsAsset(names[k++], w, count)
#define BYTES(expr) for (int i = 0; i < count; i++) b[i] = (uint8)(expr); \
  Asset_AddBytes(names[k++], b, count)
  WORDS(kRoom);
  Asset_AddRomBytes(names[k++], kRelCoords[set], count * 8);
  WORDS(kScrollX);
  WORDS(kScrollY);
  WORDS(kPlayerX);
  WORDS(kPlayerY);
  WORDS(kCameraX);
  WORDS(kCameraY);
  BYTES(Rom_Byte(kBlockset[set] + i));
  BYTES(Rom_Byte(kFloor[set] + i));
  // The palace goes by name: kPalaceNames[(v + 2) >> 1], then -1 or (index - 1) * 2.
  for (int i = 0; i < count; i++) {
    int v = (int8)Rom_Byte(kPalace[set] + i);
    int idx = (v + 2) >> 1;
    if (idx < 0)
      idx += 15;  // Python's negative index into the 15 names
    b[i] = (uint8)(idx == 0 ? -1 : (idx - 1) * 2);
  }
  Asset_AddBytes(names[k++], b, count);
  BYTES(set == 0 ? Rom_Byte(0x82d510 + i) : 0);
  BYTES(Rom_Byte(kPlane[set] + i));
  BYTES(Rom_Byte(kQuad1[set] + i) & 0x22);  // only the double x and double y bits
  BYTES(Rom_Byte(kQuad2[set] + i));
  // The house exit door: 0, 0xffff, or a door kind, x and y (bits 0 and 14 drop).
  for (int i = 0; i < count; i++) {
    uint16 x = Rom_Word(kExitDoor[set] + i * 2);
    w[i] = (x == 0 || x == 0xffff) ? x : (x & 0xbffe);
  }
  AddWordsAsset(names[k++], w, count);
  if (set == 1) {
    BYTES(Rom_Word(0x82dc40 + i * 2));
  }
  BYTES(Rom_Byte(kMusic[set] + i));
#undef WORDS
#undef BYTES
}

static void Extract_DefaultRooms(const char *name, const char *offs_name, uint32 ptrs, int count) {
  ByteArray data = { 0 };
  uint16 offsets[32];
  for (int i = 0; i < count; i++) {
    offsets[i] = (uint16)data.size;
    CopyLayer(&data, Rom_Long(ptrs + i * 3), false, false, NULL);
  }
  Asset_AddBytes(name, data.data, data.size);
  Asset_AddWords(offs_name, offsets, count);
  Bytes_Free(&data);
}

// print_dungeon_secrets: per room, offsets to lists of (position, secret), each
// ending in 0xffff. A room with no secrets points at the last list's end.
static void Extract_DungeonSecrets(void) {
  ByteArray r = { 0 };
  bool has[kNumRooms];
  for (int i = 0; i < kNumRooms * 2; i++)
    ByteArray_AppendByte(&r, 0);
  for (int i = 0; i < kNumRooms; i++) {
    uint32 ea = 0x810000 | Rom_Word(0x81db69 + i * 2);
    has[i] = Rom_Word(ea) != 0xffff;
    if (!has[i])
      continue;
    r.data[i * 2 + 0] = r.size & 0xff;
    r.data[i * 2 + 1] = (r.size >> 8) & 0xff;
    for (; Rom_Word(ea) != 0xffff; ea += 3)
      Bytes_Append(&r, Rom_Ptr(ea, 3), 3);
    ByteArray_AppendByte(&r, 0xff);
    ByteArray_AppendByte(&r, 0xff);
  }
  for (int i = 0; i < kNumRooms; i++) {
    if (!has[i]) {
      size_t l = r.size - 2;
      r.data[i * 2 + 0] = l & 0xff;
      r.data[i * 2 + 1] = (l >> 8) & 0xff;
    }
  }
  Asset_AddBytes("kDungeonSecrets", r.data, r.size);
  Bytes_Free(&r);
}

void Extract_DungeonRooms(void) {
  ByteArray data = { 0 }, headers = { 0 }, chests = { 0 };
  uint16 offsets[kNumRooms], door_offsets[kNumRooms], header_offsets[kNumRooms];
  uint16 tele_msg[kNumRooms], pits[kNumRooms];
  int num_pits = 0;

  for (int i = 0; i < kNumRooms; i++) {
    uint32 room_addr = Rom_Long(0x1f8000 + i * 3);
    if (PitsHurtPlayer(i))
      pits[num_pits++] = i;
    offsets[i] = (uint16)data.size;
    Bytes_Append(&data, Rom_Ptr(room_addr, 2), 2);  // floors, layout and quadrant
    uint32 p = room_addr + 2;
    p = CopyLayer(&data, p, false, true, NULL);
    p = CopyLayer(&data, p, false, true, NULL);
    size_t door_offset = 0;
    CopyLayer(&data, p, true, true, &door_offset);
    door_offsets[i] = (uint16)door_offset;
    uint8 header[14];
    GetRoomHeader(i, header);
    header_offsets[i] = (uint16)AppendScanBytes(&headers, header, 14);
    tele_msg[i] = Rom_Word(0x87f61d + i * 2);
    // Chests, in ROM order within the room. Bit 15 of the room marks a big chest.
    for (int j = 0; j < 504 / 3; j++) {
      uint16 room = Rom_Word(0x81e96e + j * 3);
      if ((room & 0x7fff) == i) {
        ByteArray_AppendByte(&chests, i & 0xff);
        ByteArray_AppendByte(&chests, (i >> 8) | (room & 0x8000 ? 0x80 : 0));
        ByteArray_AppendByte(&chests, Rom_Byte(0x81e96e + j * 3 + 2));
      }
    }
  }
  Asset_AddBytes("kDungeonRoom", data.data, data.size);
  Asset_AddWords("kDungeonRoomOffs", offsets, kNumRooms);
  Asset_AddWords("kDungeonRoomDoorOffs", door_offsets, kNumRooms);
  Asset_AddBytes("kDungeonRoomHeaders", headers.data, headers.size);
  Asset_AddWords("kDungeonRoomHeadersOffs", header_offsets, kNumRooms);
  Asset_AddBytes("kDungeonRoomChests", chests.data, chests.size);
  Asset_AddWords("kDungeonRoomTeleMsg", tele_msg, kNumRooms);
  Asset_AddWords("kDungeonPitsHurtPlayer", pits, num_pits);
  Bytes_Free(&data);
  Bytes_Free(&headers);
  Bytes_Free(&chests);

  static const char *const kEntranceNames[] = {
    "kEntranceData_rooms", "kEntranceData_relativeCoords", "kEntranceData_scrollX",
    "kEntranceData_scrollY", "kEntranceData_playerX", "kEntranceData_playerY",
    "kEntranceData_cameraX", "kEntranceData_cameraY", "kEntranceData_blockset",
    "kEntranceData_floor", "kEntranceData_palace", "kEntranceData_doorwayOrientation",
    "kEntranceData_startingBg", "kEntranceData_quadrant1", "kEntranceData_quadrant2",
    "kEntranceData_doorSettings", "kEntranceData_musicTrack",
  };
  static const char *const kStartingPointNames[] = {
    "kStartingPoint_rooms", "kStartingPoint_relativeCoords", "kStartingPoint_scrollX",
    "kStartingPoint_scrollY", "kStartingPoint_playerX", "kStartingPoint_playerY",
    "kStartingPoint_cameraX", "kStartingPoint_cameraY", "kStartingPoint_blockset",
    "kStartingPoint_floor", "kStartingPoint_palace", "kStartingPoint_doorwayOrientation",
    "kStartingPoint_startingBg", "kStartingPoint_quadrant1", "kStartingPoint_quadrant2",
    "kStartingPoint_doorSettings", "kStartingPoint_entrance", "kStartingPoint_musicTrack",
  };
  Extract_EntranceInfo(0, kNumEntrances, kEntranceNames);
  Extract_EntranceInfo(1, kNumStartingPoints, kStartingPointNames);

  Extract_DefaultRooms("kDungeonRoomDefault", "kDungeonRoomDefaultOffs", 0x84ef2f, 8);
  Extract_DefaultRooms("kDungeonRoomOverlay", "kDungeonRoomOverlayOffs", 0x84ecc0, 19);
  Extract_DungeonSecrets();

  Asset_AddRomWords("kDungAttrsForTile_Offs", 0x8e9000, 21);
  Asset_AddRomBytes("kDungAttrsForTile", 0x8e902a, 1024);
  Asset_AddRomWords("kMovableBlockDataInit", 0x84f1de, 198);
  Asset_AddRomWords("kTorchDataInit", 0x84f36a, 144);
  Asset_AddRomWords("kTorchDataJunk", 0x84f48a, 48);
}

// print_room's sprites, then print_dungeon_sprites. A room's list starts with its sort
// mode and ends with 0xff. A key drop after a sprite (y 0xfe or 0xfd, type 0xe4) comes
// back as (y, 0, 0xe4), and only when the sprite has exactly one drop.
void Extract_DungeonSprites(void) {
  ByteArray data = { 0 };
  uint16 offsets[kNumRooms] = { 0 };
  ByteArray_AppendByte(&data, 0);
  ByteArray_AppendByte(&data, 0xff);
  for (int i = 0; i < kNumRooms; i++) {
    uint32 ea = 0x890000 + Rom_Word(0x89d62e + i * 2);
    uint8 sort_mode = Rom_Byte(ea++);
    if (Rom_Byte(ea) == 0xff && sort_mode == 0)
      continue;
    offsets[i] = (uint16)data.size;
    ByteArray_AppendByte(&data, sort_mode);
    uint8 drop = 0;
    int drops = 0;
    for (;; ea += 3) {
      uint8 y = Rom_Byte(ea);
      uint8 x = Rom_Byte(ea + 1), type = Rom_Byte(ea + 2);
      bool is_drop = y != 0xff && type == 0xe4 && (y == 0xfe || y == 0xfd);
      if (is_drop) {
        drop = y, drops++;
        continue;
      }
      // Finish the sprite before: its drop, if it had exactly one.
      if (drops == 1) {
        ByteArray_AppendByte(&data, drop);
        ByteArray_AppendByte(&data, 0);
        ByteArray_AppendByte(&data, 0xe4);
      }
      drops = 0;
      if (y == 0xff)
        break;
      if (type != 0xe4 && x >= 0xe0)
        y &= 0x9f;  // an overlord keeps only its layer and y (bits 5-6 drop)
      ByteArray_AppendByte(&data, y);
      ByteArray_AppendByte(&data, x);
      ByteArray_AppendByte(&data, type);
    }
    ByteArray_AppendByte(&data, 0xff);
  }
  Asset_AddBytes("kDungeonSprites", data.data, data.size);
  Asset_AddWords("kDungeonSpriteOffs", offsets, kNumRooms);
  Bytes_Free(&data);
}
