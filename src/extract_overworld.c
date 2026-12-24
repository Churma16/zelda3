// The asset extractor: the overworld tables.
// Ports the round trip of extract_resources.print_overworld_area (ROM to yaml) and
// compile_resources.print_overworld_tables (yaml to assets). The yaml has one file per
// area head; a big area's other three screens get the head's values (awrite).
#include "extract.h"
#include <string.h>

enum {
  kNumAreas = 160,
  kNumTravel = 17,
  kNumOwEntrances = 129,
  kNumHoles = 19,
  kNumExits = 79,
};

static bool g_is_small[192];

static bool IsAreaHead(int i) {
  return i >= 128 || Rom_Byte(0x82a5ec + (i & 63)) == (i & 63);
}

// awrite: sets arr[key], and for a big area also the three keys of its other screens.
static void AWrite8(uint8 *arr, int area, int key, uint8 v) {
  arr[key] = v;
  if (area < 128 && !g_is_small[area])
    arr[key + 1] = arr[key + 8] = arr[key + 9] = v;
}

static void AWrite16(uint16 *arr, int area, int key, uint16 v) {
  arr[key] = v;
  if (area < 128 && !g_is_small[area])
    arr[key + 1] = arr[key + 8] = arr[key + 9] = v;
}

// get_loadoffs of the yaml's scroll_xy and load_xy, as get_exit_datas makes them.
static uint16 LoadOffs(uint16 load_offs, int scroll_x, int scroll_y) {
  int lx = ((load_offs >> 1) - (scroll_x >> 4)) & 0x3f;
  int ly = ((load_offs >> 7) - (scroll_y >> 4)) & 0x3f;
  int x = (scroll_x >> 4) + lx, y = (scroll_y >> 4) + ly;
  return (uint16)((y & 0x3f) << 7 | (x & 0x3f) << 1);
}

static void AddInt8(const char *name, const int8 *v, int n) {
  Asset_AddBytes(name, v, n);
}

static void AddInt16(const char *name, const int16 *v, int n) {
  Asset_AddWords(name, (const uint16 *)v, n);
}

static void Extract_OverworldSprites(void) {
  uint16 offs[144 * 3] = { 0 };
  ByteArray sprites = { 0 };
  uint8 gfx[256] = { 0 }, pal[256] = { 0 };
  ByteArray_AppendByte(&sprites, 0xff);
  // do_sprite_range: (first area, end area, ROM list, stages, info stage)
  static const struct { int start, end; uint32 base; int stages[2]; int info_stage; } kRanges[] = {
    { 0, 64, 0x89c881, { 0, -1 }, 0 },
    { 0, 64, 0x89c901, { 1, -1 }, 1 },
    { 0, 64, 0x89ca21, { 2, -1 }, 2 },
    { 64, 144, 0x89ca21, { 1, 2 }, 3 },
  };
  for (size_t r = 0; r < countof(kRanges); r++) {
    for (int i = kRanges[r].start; i < kRanges[r].end; i++) {
      if (!IsAreaHead(i))
        continue;
      if (i < 128) {
        int key = (i & 63) + kRanges[r].info_stage * 64;
        AWrite8(gfx, i, key, Rom_Byte(0x80fa41 + key));
        AWrite8(pal, i, key, Rom_Byte(0x80fb41 + key));
      }
      uint32 ea = 0x890000 + Rom_Word(kRanges[r].base + i * 2);
      if (Rom_Byte(ea) == 0xff)
        continue;
      for (int s = 0; s < 2; s++)
        if (kRanges[r].stages[s] >= 0)
          offs[kRanges[r].stages[s] * 144 + i] = (uint16)sprites.size;
      for (; Rom_Byte(ea) != 0xff; ea += 3)
        Bytes_Append(&sprites, Rom_Ptr(ea, 3), 3);
      ByteArray_AppendByte(&sprites, 0xff);
    }
  }
  Asset_AddWords("kOverworldSpriteOffs", offs, 144 * 3);
  Asset_AddBytes("kOverworldSprites", sprites.data, sprites.size);
  Asset_AddBytes("kOverworldSpriteGfx", gfx, 256);
  Asset_AddBytes("kOverworldSpritePalettes", pal, 256);
  Bytes_Free(&sprites);
}

void Extract_OverworldTables(void) {
  uint8 aux_theme[128] = { 0 }, bg_pal[136] = { 0 }, music[256] = { 0 }, music2[96] = { 0 };
  uint8 is_small[192] = { 0 };
  uint16 sign_text[128] = { 0 };
  for (int i = 0; i < 192; i++)
    g_is_small[i] = Rom_Byte(0x82f88d + i) != 0;
  for (int i = 0; i < kNumAreas; i++) {
    if (!IsAreaHead(i))
      continue;
    is_small[i] = g_is_small[i];
    if (i < 128)
      AWrite8(aux_theme, i, i, Rom_Byte(0x80fc9c + i));
    if (i < 136)
      AWrite8(bg_pal, i, i, Rom_Byte(0x80fd1c + i));
    if (i < 128)
      AWrite16(sign_text, i, i, Rom_Word(0x87f51d + i * 2));
    if (i < 64) {
      for (int k = 0; k < 4; k++)
        AWrite8(music, i, i + k * 64, Rom_Byte(0x82c303 + i + k * 64));
    } else {
      AWrite8(music2, i, i - 64, Rom_Byte(0x82c403 + i - 64));
    }
  }
  Asset_AddBytes("kOverworldMapIsSmall", is_small, 192);
  Asset_AddBytes("kOverworldAuxTileThemeIndexes", aux_theme, 128);
  Asset_AddBytes("kOverworldBgPalettes", bg_pal, 136);
  Asset_AddWords("kOverworld_SignText", sign_text, 128);
  Asset_AddBytes("kOwMusicSets", music, 256);
  Asset_AddBytes("kOwMusicSets2", music2, 96);

  // Bird travel and whirlpools. The yaml lists them by area, so the whirlpools
  // (travel 9 and up) get their numbers in area order.
  uint16 tr[8][kNumTravel] = { { 0 } }, whirlpool_areas[8] = { 0 };
  int8 tr_unk1[kNumTravel] = { 0 }, tr_unk3[kNumTravel] = { 0 };
  int next_whirlpool = 0;
  for (int area = 0; area < kNumAreas; area++) {
    if (!IsAreaHead(area))
      continue;
    for (int i = 0; i < kNumTravel; i++) {
      if (Rom_Word(0x82eae5 + i * 2) != area)
        continue;
      int j = i;
      if (i >= 9) {
        whirlpool_areas[next_whirlpool] = Rom_Word(0x82ecf8 + (i - 9) * 2);
        j = next_whirlpool++ + 9;
      }
      tr[0][j] = area;
      tr[1][j] = Rom_Word(0x82eb07 + i * 2);  // the extractor checks it round trips
      tr[2][j] = Rom_Word(0x82eb4b + i * 2);
      tr[3][j] = Rom_Word(0x82eb29 + i * 2);
      tr[4][j] = Rom_Word(0x82eb8f + i * 2);
      tr[5][j] = Rom_Word(0x82eb6d + i * 2);
      tr[6][j] = Rom_Word(0x82ebd3 + i * 2);
      tr[7][j] = Rom_Word(0x82ebb1 + i * 2);
      tr_unk1[j] = (int8)Rom_Byte(0x82ebf5 + i * 2);
      tr_unk3[j] = (int8)Rom_Byte(0x82ec17 + i * 2);
    }
  }
  static const char *const kTravelNames[8] = {
    "kBirdTravel_ScreenIndex", "kBirdTravel_Map16LoadSrcOff", "kBirdTravel_ScrollX",
    "kBirdTravel_ScrollY", "kBirdTravel_LinkXCoord", "kBirdTravel_LinkYCoord",
    "kBirdTravel_CameraXScroll", "kBirdTravel_CameraYScroll",
  };
  for (int k = 0; k < 8; k++)
    Asset_AddWords(kTravelNames[k], tr[k], kNumTravel);
  AddInt8("kBirdTravel_Unk1", tr_unk1, kNumTravel);
  AddInt8("kBirdTravel_Unk3", tr_unk3, kNumTravel);
  Asset_AddWords("kWhirlpoolAreas", whirlpool_areas, 8);

  // Overworld entrances: the area, the position (only x and y survive) and the id.
  uint16 ent_area[kNumOwEntrances], ent_pos[kNumOwEntrances];
  uint8 ent_id[kNumOwEntrances];
  for (int i = 0; i < kNumOwEntrances; i++) {
    ent_area[i] = Rom_Word(0x9bb96f + i * 2);
    ent_pos[i] = Rom_Word(0x9bba71 + i * 2) & 0x1ffe;
    ent_id[i] = Rom_Byte(0x9bbb73 + i);
  }
  Asset_AddWords("kOverworld_Entrance_Area", ent_area, kNumOwEntrances);
  Asset_AddWords("kOverworld_Entrance_Pos", ent_pos, kNumOwEntrances);
  Asset_AddBytes("kOverworld_Entrance_Id", ent_id, kNumOwEntrances);

  // Holes, sorted by (entrance, position, area) as the compiler sorts them.
  struct { int entrance, pos, area; } holes[kNumHoles], t;
  int num_holes = 0;
  for (int area = 0; area < kNumAreas; area++) {
    if (!IsAreaHead(area))
      continue;
    for (int i = 0; i < kNumHoles; i++) {
      if (Rom_Word(0x9bb826 + i * 2) != area)
        continue;
      int pos = Rom_Word(0x9bb800 + i * 2) + 0x400;
      int x = (pos >> 1) & 0x3f, y = (pos >> 7) & 0x3f;
      holes[num_holes].entrance = Rom_Byte(0x9bb84c + i);
      holes[num_holes].pos = x << 1 | ((y - 8) & 0x3f) << 7;
      holes[num_holes].area = area;
      num_holes++;
    }
  }
  for (int i = 1; i < num_holes; i++) {
    for (int j = i; j > 0; j--) {
      bool less = holes[j].entrance != holes[j - 1].entrance ? holes[j].entrance < holes[j - 1].entrance :
                  holes[j].pos != holes[j - 1].pos ? holes[j].pos < holes[j - 1].pos :
                  holes[j].area < holes[j - 1].area;
      if (!less)
        break;
      t = holes[j], holes[j] = holes[j - 1], holes[j - 1] = t;
    }
  }
  uint16 hole_area[kNumHoles] = { 0 }, hole_pos[kNumHoles] = { 0 };
  uint8 hole_entrance[kNumHoles] = { 0 };
  for (int i = 0; i < num_holes; i++) {
    hole_area[i] = holes[i].area;
    hole_pos[i] = holes[i].pos;
    hole_entrance[i] = holes[i].entrance;
  }
  Asset_AddWords("kFallHole_Area", hole_area, kNumHoles);
  Asset_AddWords("kFallHole_Pos", hole_pos, kNumHoles);
  Asset_AddBytes("kFallHole_Entrances", hole_entrance, kNumHoles);

  // Exits. Doors keep their kind, x and y (bits 0 and 14 drop).
  uint8 exit_screen[kNumExits] = { 0 };
  uint16 ex[10][kNumExits] = { { 0 } };
  int8 ex_unk1[kNumExits] = { 0 }, ex_unk3[kNumExits] = { 0 };
  uint16 sp_top[16] = { 0 }, sp_bottom[16] = { 0 }, sp_left[16] = { 0 }, sp_right[16] = { 0 };
  uint16 sp_left_edge[16] = { 0 };
  int16 sp_tab[4][16] = { { 0 } };
  uint8 sp_dir[16] = { 0 }, sp_spr_gfx[16] = { 0 }, sp_aux_gfx[16] = { 0 };
  uint8 sp_pal_bg[16] = { 0 }, sp_pal_spr[16] = { 0 };
  for (int area = 0; area < kNumAreas; area++) {
    if (!IsAreaHead(area))
      continue;
    for (int i = 0; i < kNumExits; i++) {
      if (Rom_Byte(0x82de28 + i) != area)
        continue;
      int base_x = (area & 7) << 9, base_y = (area & 56) << 6;
      uint16 room = Rom_Word(0x82dd8a + i * 2);
      uint16 scroll_x = Rom_Word(0x82dfb3 + i * 2), scroll_y = Rom_Word(0x82df15 + i * 2);
      exit_screen[i] = area;
      ex[0][i] = room;
      ex[1][i] = LoadOffs(Rom_Word(0x82de77 + i * 2), scroll_x - base_x, scroll_y - base_y);
      ex[2][i] = scroll_x;
      ex[3][i] = scroll_y;
      ex[4][i] = Rom_Word(0x82e0ef + i * 2);
      ex[5][i] = Rom_Word(0x82e051 + i * 2);
      ex[6][i] = Rom_Word(0x82e22b + i * 2);
      ex[7][i] = Rom_Word(0x82e18d + i * 2);
      uint16 ndoor = Rom_Word(0x82e367 + i * 2), fdoor = Rom_Word(0x82e405 + i * 2);
      if (fdoor != 0)
        ex[9][i] = fdoor & 0xbffe;
      else if (ndoor != 0)
        ex[8][i] = ndoor & 0xbffe;
      ex_unk1[i] = (int8)Rom_Byte(0x82e2c9 + i);
      ex_unk3[i] = (int8)Rom_Byte(0x82e318 + i);
      if (room >= 0x180 && room < 0x190) {
        int j = room - 0x180;
        sp_dir[j] = Rom_Byte(0x82e801 + j) & 0xfe;
        sp_spr_gfx[j] = Rom_Byte(0x82e811 + j);
        sp_aux_gfx[j] = Rom_Byte(0x82e821 + j);
        sp_pal_bg[j] = Rom_Byte(0x82e831 + j);
        sp_pal_spr[j] = Rom_Byte(0x82e841 + j);
        sp_top[j] = Rom_Word(0x82e6e1 + j * 2);
        sp_bottom[j] = Rom_Word(0x82e701 + j * 2);
        sp_left[j] = Rom_Word(0x82e721 + j * 2);
        sp_right[j] = Rom_Word(0x82e741 + j * 2);
        sp_left_edge[j] = Rom_Word(0x82e7e1 + j * 2);
        sp_tab[0][j] = (int16)Rom_Word(0x82e761 + j * 2);  // unk4
        sp_tab[1][j] = (int16)Rom_Word(0x82e7a1 + j * 2);  // unk5
        sp_tab[2][j] = (int16)Rom_Word(0x82e781 + j * 2);  // unk6
        sp_tab[3][j] = (int16)Rom_Word(0x82e7c1 + j * 2);  // unk7
      }
    }
  }
  static const char *const kExitNames[10] = {
    "kExitDataRooms", "kExitData_Map16LoadSrcOff", "kExitData_ScrollX", "kExitData_ScrollY",
    "kExitData_XCoord", "kExitData_YCoord", "kExitData_CameraXScroll", "kExitData_CameraYScroll",
    "kExitData_NormalDoor", "kExitData_FancyDoor",
  };
  Asset_AddBytes("kExitData_ScreenIndex", exit_screen, kNumExits);
  for (int k = 0; k < 10; k++)
    Asset_AddWords(kExitNames[k], ex[k], kNumExits);
  AddInt8("kExitData_Unk1", ex_unk1, kNumExits);
  AddInt8("kExitData_Unk3", ex_unk3, kNumExits);
  Asset_AddWords("kSpExit_Top", sp_top, 16);
  Asset_AddWords("kSpExit_Bottom", sp_bottom, 16);
  Asset_AddWords("kSpExit_Left", sp_left, 16);
  Asset_AddWords("kSpExit_Right", sp_right, 16);
  AddInt16("kSpExit_Tab4", sp_tab[0], 16);
  AddInt16("kSpExit_Tab5", sp_tab[1], 16);
  AddInt16("kSpExit_Tab6", sp_tab[2], 16);
  AddInt16("kSpExit_Tab7", sp_tab[3], 16);
  Asset_AddWords("kSpExit_LeftEdgeOfMap", sp_left_edge, 16);
  Asset_AddBytes("kSpExit_Dir", sp_dir, 16);
  Asset_AddBytes("kSpExit_SprGfx", sp_spr_gfx, 16);
  Asset_AddBytes("kSpExit_AuxGfx", sp_aux_gfx, 16);
  Asset_AddBytes("kSpExit_PalBg", sp_pal_bg, 16);
  Asset_AddBytes("kSpExit_PalSpr", sp_pal_spr, 16);

  // Secrets under bushes and rocks: per area an offset to its list of
  // (position, secret), ending in 0xffff. An area with none points at the last end.
  uint16 secret_offs[128];
  bool has_offs[128] = { 0 };
  ByteArray secrets = { 0 };
  for (int i = 0; i < 128; i++) {
    if (!IsAreaHead(i))
      continue;
    uint32 ea = 0x9b0000 | Rom_Word(0x9bc2f9 + i * 2);
    if (Rom_Word(ea) == 0xffff)
      continue;
    AWrite16(secret_offs, i, i, (uint16)secrets.size);
    has_offs[i] = true;
    if (!g_is_small[i])
      has_offs[i + 1] = has_offs[i + 8] = has_offs[i + 9] = true;
    for (; Rom_Word(ea) != 0xffff; ea += 3)
      Bytes_Append(&secrets, Rom_Ptr(ea, 3), 3);
    ByteArray_AppendByte(&secrets, 0xff);
    ByteArray_AppendByte(&secrets, 0xff);
  }
  for (int i = 0; i < 128; i++)
    if (!has_offs[i])
      secret_offs[i] = (uint16)(secrets.size - 2);
  Asset_AddWords("kOverworldSecrets_Offs", secret_offs, 128);
  Asset_AddBytes("kOverworldSecrets", secrets.data, secrets.size);
  Bytes_Free(&secrets);

  Extract_OverworldSprites();
  Asset_AddRomBytes("kMap8DataToTileAttr", 0x8e9459, 512);
  Asset_AddRomBytes("kSomeTileAttr", 0x9bf110, 3824);
}
