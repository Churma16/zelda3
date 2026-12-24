// Modern mode: the modern start menu (Q-12 in docs/modern-tracker.md, key ModernMenu).
// Start in player control opens it in place of the game's item menu. It draws as the
// detailed maps do: the whole frame at 4 times the SNES resolution, in place of the PPU
// frame, so it is there on the frame of the press and nothing slides. The game holds still
// while it is open (A5). detailmap_state says that it is open (kDetailedMap_Menu).
// It keeps the rules of the game's menu: the cursor is the Y item (hud_cur_item), the d-pad
// moves it among the items Link has, and the menu closes with Start. The icons are the
// game's own HUD tiles, read from VRAM.
#include <stdio.h>
#include <string.h>
#include "modern.h"
#include "detailed_map.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "hud.h"
#include "messaging.h"
#include "snes/ppu.h"

enum {
  kMenu_SfxOpen = 17,   // the sounds of the game's menu
  kMenu_SfxClose = 18,
  kMenu_Cols = 5,
  kMenu_Rows = 4,
  kMenu_Cell = 104,     // an item cell
  kMenu_IconUnit = 5,   // canvas pixels per icon pixel in the item cells
  kMenu_ItemsW = 560,   // the two panels
  kMenu_GearW = 400,
  kMenu_Gap = 16,
  kMenu_RowH = 52,      // a row of the equipment and bottle lists
  kMenu_RowUnit = 3,
  kMenu_TagW = 24,      // the tag of a button on an item cell
  kMenu_TagH = 30,
  kMenu_Panel = 0x0a0d12,
  kMenu_Gold = 0xc8a050,
  kMenu_Slot = 0x161b24,
  kMenu_Chosen = 0x2c3850,
  kMenu_Text = 0xe0e0e0,
  kMenu_Dim = 0x808080,
  // Rows of the game's icon table (Hud_GetItemBoxPtr); a level is 4 entries on.
  kMenu_IconBottle = 15,
  kMenu_IconGloves = 20,
  kMenu_IconBoots = 21,
  kMenu_IconFlippers = 22,
  kMenu_IconMoonPearl = 23,
  kMenu_IconSword = 25,
  kMenu_IconShield = 26,
  kMenu_IconArmor = 27,
};

static int g_menu_repeat;  // frames a direction has been held, for key repeat
bool g_host_has_settings, g_host_wants_settings;
// The entries in the title line, above the items: the cursor is on one of them, or on an item.
enum { kEntry_None, kEntry_Settings, kEntry_Quit };
static int g_menu_entry;

void ModernMenu_Open(void) {
  detailmap_state = kDetailedMap_Menu;
  g_menu_repeat = 0;
  g_menu_entry = kEntry_None;
  // As Hud_Init: the Y item is one that Link has, and a bottle is chosen.
  Hud_SearchForEquippedItem();
  Hud_SelectBottle();
  sound_effect_2 = kMenu_SfxOpen;
}

// What the game's menu does as it closes (Hud_UpdateHud, Hud_CloseMenu).
static void Menu_Close(void) {
  detailmap_state = 0;
  Hud_Rebuild();
  Hud_UpdateEquippedItem();
  if (current_item_y != 5 && current_item_y != 6) {
    eq_debug_variable = 2;
    link_debug_value_1 = 0;
  } else {
    eq_debug_variable = 0;
  }
}

// The item that the d-pad moves: the Y item, or the item of a held X, L or R (SwitchLR).
static uint8 Menu_CursorItem(void) {
  return *GetCurrentItemButtonPtr(GetCurrentItemButtonIndex());
}

// A new press of a direction, or its repeat while held: 0 up, 1 down, 2 left, 3 right, or -1.
int Menu_Direction(void) {
  static const uint8 kBits[4] = { kJoypadH_Up, kJoypadH_Down, kJoypadH_Left, kJoypadH_Right };
  uint8 held = joypad1H_last & kJoypadH_AnyDir, hit = filtered_joypad_H & kJoypadH_AnyDir;
  g_menu_repeat = held ? g_menu_repeat + 1 : 0;
  if (!hit && g_menu_repeat > 16 && (g_menu_repeat & 7) == 0)
    hit = held;
  for (int i = 0; i < 4; i++)
    if (hit & kBits[i])
      return i;
  return -1;
}

static void Menu_NextBottle(void) {
  int old = (link_item_bottle_index - 1) & 3, i = old;
  do {
    i = (i + 1) & 3;
  } while (!link_bottle_info[i] && i != old);
  if (i != old && link_bottle_info[i]) {
    link_item_bottle_index = i + 1;
    sound_effect_2 = kDmap_Tick;
  }
}

static bool Menu_CanReorder(void) {
  return (enhanced_features0 & kFeatures0_SwitchLR) && hud_cur_item != 0;
}

// True when Link has no item above the cursor's item, in its column, or no item at all.
static bool Menu_NothingAbove(void) {
  uint8 cursor = Menu_CursorItem();
  int pos = Hud_GetItemCount() - 1;
  while (pos >= 0 && Hud_GetItemAtPosition(pos) != cursor)
    pos--;
  while ((pos -= kMenu_Cols) >= 0)
    if (Hud_HaveItem(Hud_GetItemAtPosition(pos)))
      return false;
  return true;
}

static bool Menu_HasEntry(int entry) {
  return entry == kEntry_Settings ? g_host_has_settings : sram_progress_indicator != 0;
}

// As when the player chooses it in the game's save choice (Module0E_0B_SaveMenu).
static void Menu_SaveAndQuit(void) {
  Menu_Close();
  sound_effect_ambient = 15;
  main_module_index = 23;
  submodule_index = 1;
  index_of_changable_dungeon_objs[0] = index_of_changable_dungeon_objs[1] = 0;
}

bool ModernMenu_HoldsGame(void) {
  if (!(enhanced_features1 & kFeatures1_ModernMenu) || (main_module_index != 7 && main_module_index != 9)) {
    detailmap_state = 0;
    return false;
  }
  if (filtered_joypad_H & (kJoypadH_Start | kJoypadH_B)) {
    Menu_Close();
    sound_effect_2 = kMenu_SfxClose;
    return true;
  }
  // As in the game's menu, Select goes on to the save choice.
  if ((filtered_joypad_H & kJoypadH_Select) && sram_progress_indicator) {
    Menu_Close();
    overworld_map_state = 0;
    DisplaySelectMenu();
    return true;
  }
  int dir = Menu_Direction();
  if (g_menu_entry) {
    // Down goes back to the items, left to Settings and right to Save and quit.
    int entry = dir == 1 ? kEntry_None : dir == 2 ? kEntry_Settings : kEntry_Quit;
    if ((filtered_joypad_L & kJoypadL_A) && g_menu_entry == kEntry_Settings)
      g_host_wants_settings = true;
    else if (filtered_joypad_L & kJoypadL_A)
      Menu_SaveAndQuit();
    else if (dir >= 1 && entry != g_menu_entry && (!entry || Menu_HasEntry(entry)))
      g_menu_entry = entry, sound_effect_2 = kDmap_Tick;
    return true;
  }
  if ((filtered_joypad_L & kJoypadL_A) && Menu_CursorItem() == kHudItem_BottleOld)
    Menu_NextBottle();
  if (dir >= 0) {
    // Y with the d-pad moves the Y item to another place in the order (SwitchLR).
    bool reorder = Menu_CanReorder() && (joypad1H_last & kJoypadH_Y) && !(joypad1L_last & kJoypadL_X);
    int entry = Menu_HasEntry(kEntry_Settings) ? kEntry_Settings : kEntry_Quit;
    if (dir == 0 && !reorder && Menu_HasEntry(entry) && Menu_NothingAbove())
      g_menu_entry = entry, sound_effect_2 = kDmap_Tick;
    else if (Hud_MenuStep(dir, reorder))
      sound_effect_2 = kDmap_Tick;
  }
  return true;
}

static const uint16 *g_menu_tiles;  // in place of the tiles in VRAM

void Menu_SetTiles(const uint16 *tiles) {
  g_menu_tiles = tiles;
}

// Tiles of BG3 (the HUD's layer) as the tilemap entries name them, |cols| x |rows| of them
// (at most 2 x 2), with the top left at (x, y). A tile pixel is |unit| canvas pixels wide.
// The tiles have a black ground, for the game's black menu. The black that touches the edge
// is left out, so an icon stands on the panel.
void Menu_Tiles(DmapCanvas *cv, int x, int y, const uint16 *entries, int cols, int rows, int unit) {
  enum { kGround = 0, kInk = 1, kOutside = 2 };
  Ppu *ppu = g_zenv.ppu;
  uint32 color[16 * 16];
  uint8 kind[16 * 16], stack[16 * 16];
  int w = cols * 8, h = rows * 8, top = 0;
  for (int t = 0; t < cols * rows; t++) {
    uint16 entry = entries[t];
    int tile = entry & 0x3ff, pal = (entry >> 10) & 7;
    bool hflip = (entry & 0x4000) != 0, vflip = (entry & 0x8000) != 0;
    const uint16 *data = g_menu_tiles ? g_menu_tiles + tile * 8
                                      : &ppu->vram[(ppu->bgLayer[2].tileAdr + tile * 8) & 0x7fff];
    for (int row = 0; row < 8; row++) {
      uint16 bits = data[vflip ? 7 - row : row];
      for (int col = 0; col < 8; col++) {
        int bit = hflip ? col : 7 - col;
        int idx = (bits >> bit & 1) | (bits >> (bit + 8) & 1) << 1;
        int i = (t / cols * 8 + row) * w + t % cols * 8 + col;
        color[i] = idx ? Overlay_CgramToXrgb(ppu->cgram[pal * 4 + idx]) : 0;
        kind[i] = color[i] ? kInk : kGround;
      }
    }
  }
  for (int i = 0; i < w * h; i++)
    if (kind[i] == kGround && (i < w || i >= w * (h - 1) || i % w == 0 || i % w == w - 1))
      kind[i] = kOutside, stack[top++] = i;
  while (top) {
    int i = stack[--top];
    int next[4] = { i % w ? i - 1 : -1, i % w != w - 1 ? i + 1 : -1, i - w, i + w };
    for (int n = 0; n < 4; n++)
      if (next[n] >= 0 && next[n] < w * h && kind[next[n]] == kGround)
        kind[next[n]] = kOutside, stack[top++] = next[n];
  }
  for (int i = 0; i < w * h; i++)
    if (kind[i] != kOutside)
      Dmap_Fill(cv, x + i % w * unit, y + i / w * unit, unit, unit, color[i], 256);
}

void Menu_Border(DmapCanvas *cv, int x, int y, int w, int h, int t, uint32 color) {
  Dmap_Fill(cv, x, y, w, t, color, 256);
  Dmap_Fill(cv, x, y + h - t, w, t, color, 256);
  Dmap_Fill(cv, x, y, t, h, color, 256);
  Dmap_Fill(cv, x + w - t, y, t, h, color, 256);
}

// A panel in the style of the maps' checklist.
static void Menu_DrawPanel(DmapCanvas *cv, int x, int y, int w, int h, const char *title) {
  Dmap_Fill(cv, x, y, w, h, kMenu_Panel, 230);
  Dmap_Fill(cv, x, y, w, 3, kMenu_Gold, 256);
  Dmap_Fill(cv, x, y + h - 3, w, 3, kMenu_Gold, 256);
  Dmap_Text(cv, x + 20, y + 12, title, kDmap_FontScale, kDmap_TitleColor);
}

static void Menu_DrawHeading(DmapCanvas *cv, int x, int y, int w, const char *text) {
  Dmap_Text(cv, x, y, text, kDmap_FontScale, kMenu_Gold);
  Dmap_Fill(cv, x, y + 16 * kDmap_FontScale + 1, w, 2, kMenu_Gold, 120);
}

// |caps| ("BOOK OF MUDORA") as a name ("Book of Mudora").
static const char *Menu_Name(const char *caps, char *buf, size_t size) {
  bool start = true;
  size_t i = 0;
  for (; caps[i] && i + 1 < size; i++) {
    char c = caps[i];
    buf[i] = (!start && c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
    start = c == ' ';
  }
  buf[i] = 0;
  char *of = strstr(buf, " Of ");
  if (of)
    of[1] = 'o';
  return buf;
}

// One line of a list: an icon, then a name. |chosen| marks it as the maps mark a row.
static void Menu_DrawRow(DmapCanvas *cv, int x, int y, int w, const uint16 *icon, const char *name, bool chosen) {
  int size = 16 * kMenu_RowUnit;
  if (chosen) {
    Dmap_Fill(cv, x - 12, y - 2, w + 24, size + 4, kMenu_Chosen, 256);
    Dmap_Fill(cv, x - 12, y - 2, 5, size + 4, kDmap_TitleColor, 256);
  }
  Dmap_Fill(cv, x, y, size, size, kMenu_Slot, 256);
  if (icon)
    Menu_Tiles(cv, x, y, icon, 2, 2, kMenu_RowUnit);
  if (name)
    Dmap_Text(cv, x + size + 16, y + (size - 16 * kDmap_FontScale) / 2, name, kDmap_FontScale, kMenu_Text);
}

// Under the item grid: the name of the cursor's item and what goes with it.
static void Menu_DrawChoice(DmapCanvas *cv, int x, int y, int w) {
  char buf[32], line[48];
  uint8 item = Menu_CursorItem();
  if (!item) {
    Dmap_Text(cv, x, y + 8, Hud_HaveAnyItems() ? "No item" : "No items yet", kDmap_FontScale, kMenu_Dim);
    return;
  }
  Dmap_Text(cv, x, y, Menu_Name(ItemBar_GetItemName(item), buf, sizeof(buf)), 3, kDmap_TitleColor);
  y += 16 * 3 + 8;
  if (item == kHudItem_Bombs) {
    snprintf(line, sizeof(line), "%d of %d", link_item_bombs, kMaxBombsForLevel[link_bomb_upgrades & 7]);
    Dmap_Text(cv, x, y, line, kDmap_FontScale, kMenu_Text);
  } else if (item == 1) {
    snprintf(line, sizeof(line), "%d of %d arrows", link_num_arrows, kMaxArrowsForLevel[link_arrow_upgrades & 7]);
    Dmap_Text(cv, x, y, line, kDmap_FontScale, kMenu_Text);
  } else if (item == kHudItem_BottleOld) {
    for (int i = 0; i < 4; i++) {
      uint8 holds = link_bottle_info[i];
      if (!holds)
        continue;
      Menu_DrawRow(cv, x + 12, y, w - 24, Hud_GetItemBoxPtr(kMenu_IconBottle) + (holds < 9 ? holds : 0) * 4,
                   Menu_Name(ItemBar_GetBottleName(holds), buf, sizeof(buf)), i + 1 == link_item_bottle_index);
      y += kMenu_RowH;
    }
  }
}

static void Menu_DrawItems(DmapCanvas *cv, int px, int py, int pw, int ph) {
  static const char *const kButtons[4] = { "Y", "X", "L", "R" };
  Menu_DrawPanel(cv, px, py, pw, ph, "Items");
  bool buttons = (enhanced_features0 & kFeatures0_SwitchLR) != 0;
  int held = GetCurrentItemButtonIndex();
  uint8 cursor = Menu_CursorItem();
  if (buttons) {
    char line[24];
    snprintf(line, sizeof(line), "%s button", kButtons[held]);
    Dmap_Text(cv, px + pw - 20 - Dmap_TextWidth(line, kDmap_FontScale), py + 12, line, kDmap_FontScale, kMenu_Gold);
  }
  int gx = px + (pw - kMenu_Cols * kMenu_Cell) / 2, gy = py + 56;
  int icon = 16 * kMenu_IconUnit, pad = (kMenu_Cell - icon) / 2;
  for (int pos = 0; pos < kMenu_Cols * kMenu_Rows && pos < Hud_GetItemCount(); pos++) {
    uint8 item = Hud_GetItemAtPosition(pos);
    int cx = gx + pos % kMenu_Cols * kMenu_Cell, cy = gy + pos / kMenu_Cols * kMenu_Cell;
    bool chosen = item == cursor && !g_menu_entry;
    Dmap_Fill(cv, cx + 3, cy + 3, kMenu_Cell - 6, kMenu_Cell - 6, chosen ? kMenu_Chosen : kMenu_Slot, 256);
    if (chosen)
      Menu_Border(cv, cx + 3, cy + 3, kMenu_Cell - 6, kMenu_Cell - 6, 3, kDmap_TitleColor);
    if (!Hud_HaveItem(item))
      continue;
    Menu_Tiles(cv, cx + pad, cy + pad, Hud_GetItemIconTiles(item), 2, 2, kMenu_IconUnit);
    if (!buttons)
      continue;
    // The buttons that hold this item, one in each corner. R belongs to the item bar and L
    // to the lock-on when those are on.
    for (int b = 0; b < 4; b++) {
      if (*GetCurrentItemButtonPtr(b) != item ||
          (b == 2 && (enhanced_features1 & kFeatures1_LockOn)) || (b == 3 && (enhanced_features1 & kFeatures1_ItemBar)))
        continue;
      int tx = (b & 1) ? cx + kMenu_Cell - 6 - kMenu_TagW : cx + 6, ty = (b & 2) ? cy + kMenu_Cell - 6 - kMenu_TagH : cy + 6;
      Dmap_Fill(cv, tx, ty, kMenu_TagW, kMenu_TagH, b == held ? kDmap_TitleColor : 0x2a3040, 256);
      Dmap_Text(cv, tx + (kMenu_TagW - Dmap_TextWidth(kButtons[b], kDmap_FontScale)) / 2, ty - 1, kButtons[b],
                kDmap_FontScale, b == held ? 0x101010 : kMenu_Text);
    }
  }
  Menu_DrawChoice(cv, px + 24, gy + kMenu_Rows * kMenu_Cell + 16, pw - 48);
}

// The pendants, or from the Dark World on the crystals: the same choice as the game's menu.
bool Menu_QuestIsCrystals(void) {
  return sram_progress_indicator >= 3;
}

void Menu_QuestIcon(DmapCanvas *cv, int x, int y, int i, int unit) {
  static const uint16 kPendants[4][4] = {
    { 0x313b, 0x313c, 0x313d, 0x313e },  // not found yet
    { 0x252b, 0x252c, 0x252d, 0x252e }, { 0x2d2b, 0x2d2c, 0x2d2d, 0x2d2e }, { 0x3d2b, 0x3d2c, 0x3d2d, 0x3d2e },
  };
  static const uint16 kCrystals[2][2] = { { 0x3146, 0x3147 }, { 0x2d44, 0x2d45 } };
  if (Menu_QuestIsCrystals())
    Menu_Tiles(cv, x, y, kCrystals[link_has_crystals >> i & 1], 2, 1, unit);
  else
    Menu_Tiles(cv, x, y, kPendants[(link_which_pendants >> i & 1) ? i + 1 : 0], 2, 2, unit);
}

static void Menu_DrawQuest(DmapCanvas *cv, int x, int y, int w) {
  bool crystals = Menu_QuestIsCrystals();
  Menu_DrawHeading(cv, x, y, w, crystals ? "Crystals" : "Pendants");
  for (int i = 0; i < (crystals ? 7 : 3); i++)
    Menu_QuestIcon(cv, crystals ? x - 16 + i * 50 : x + 8 + i * 96, y + (crystals ? 52 : 44), i, crystals ? 5 : 4);
}

// The pieces of heart, and in a dungeon its map, compass and big key.
static void Menu_DrawFinds(DmapCanvas *cv, int x, int y, int w) {
  static const uint16 kHeartPieces[4][4] = {
    { 0x2484, 0x6484, 0x2485, 0x6485 }, { 0x24ad, 0x6484, 0x2485, 0x6485 },
    { 0x24ad, 0x6484, 0x24ae, 0x6485 }, { 0x24ad, 0x64ad, 0x24ae, 0x6485 },
  };
  static const uint16 kDungeonMap[4] = { 0x28de, 0x28df, 0x28ee, 0x28ef };
  static const uint16 kCompass[4] = { 0x24bf, 0x64bf, 0x2ccf, 0x6ccf };
  static const uint16 kBigKey[2][4] = { { 0x28d6, 0x68d6, 0x28e6, 0x28e7 }, { 0x354b, 0x354c, 0x354d, 0x354e } };
  int size = 16 * kMenu_RowUnit, half = w / 2;
  char line[16];
  bool dungeon = (uint8)cur_palace_index_x2 != 0xff;
  Menu_DrawHeading(cv, x, y, dungeon ? half - 12 : w, "Heart pieces");
  Menu_Tiles(cv, x, y + 44, kHeartPieces[link_heart_pieces & 3], 2, 2, kMenu_RowUnit);
  snprintf(line, sizeof(line), "%d of 4", link_heart_pieces & 3);
  Dmap_Text(cv, x + size + 12, y + 44 + (size - 16 * kDmap_FontScale) / 2, line, kDmap_FontScale, kMenu_Text);
  if (!dungeon)
    return;
  x += half;
  Menu_DrawHeading(cv, x, y, w - half, "Dungeon");
  int shift = (uint8)cur_palace_index_x2 >> 1;
  const uint16 *icons[3] = {
    (link_dungeon_map << shift) & 0x8000 ? kDungeonMap : NULL,
    (link_compass << shift) & 0x8000 ? kCompass : NULL,
    (link_bigkey << shift) & 0x8000 ? kBigKey[CheckPalaceItemPosession() & 1] : NULL,
  };
  for (int i = 0; i < 3; i++) {
    Dmap_Fill(cv, x + i * (size + 8), y + 44, size, size, kMenu_Slot, 256);
    if (icons[i])
      Menu_Tiles(cv, x + i * (size + 8), y + 44, icons[i], 2, 2, kMenu_RowUnit);
  }
}

static void Menu_DrawGear(DmapCanvas *cv, int px, int py, int pw, int ph) {
  static const char *const kSwords[5] = { NULL, "Fighter's Sword", "Master Sword", "Tempered Sword", "Golden Sword" };
  static const char *const kShields[4] = { NULL, "Fighter's Shield", "Red Shield", "Mirror Shield" };
  static const char *const kMails[3] = { "Green Mail", "Blue Mail", "Red Mail" };
  static const char *const kGloves[3] = { NULL, "Power Glove", "Titan's Mitt" };
  Menu_DrawPanel(cv, px, py, pw, ph, "Equipment");
  int x = px + 24, y = py + 56, w = pw - 48;
  uint8 sword = link_sword_type == 0xff ? 0 : link_sword_type;
  struct { int icon; int level; const char *name; } rows[7] = {
    { kMenu_IconSword, sword, sword < 5 ? kSwords[sword] : NULL },
    { kMenu_IconShield, link_shield_type, link_shield_type < 4 ? kShields[link_shield_type] : NULL },
    { kMenu_IconArmor, link_armor, link_armor < 3 ? kMails[link_armor] : NULL },
    { kMenu_IconGloves, link_item_gloves, link_item_gloves < 3 ? kGloves[link_item_gloves] : NULL },
    { kMenu_IconBoots, link_item_boots != 0, link_item_boots ? "Pegasus Shoes" : NULL },
    { kMenu_IconFlippers, link_item_flippers != 0, link_item_flippers ? "Zora's Flippers" : NULL },
    { kMenu_IconMoonPearl, link_item_moon_pearl != 0, link_item_moon_pearl ? "Moon Pearl" : NULL },
  };
  for (int i = 0; i < 7; i++, y += kMenu_RowH)
    Menu_DrawRow(cv, x, y, w, rows[i].name ? Hud_GetItemBoxPtr(rows[i].icon) + rows[i].level * 4 : NULL, rows[i].name, false);

  // What Link can do, as the game's menu lists it. The gloves raise the lift.
  static const struct { uint8 flag; const char *name; } kAbilities[6] = {
    { 0x80, "Lift" }, { 0x40, "Read" }, { 0x20, "Talk" }, { 0x08, "Pull" }, { 0x04, "Run" }, { 0x02, "Swim" },
  };
  y += 4;
  int cw = (w - 16) / 3;
  for (int i = 0; i < 6; i++) {
    int cx = x + i % 3 * (cw + 8), cy = y + i / 3 * 40;
    char name[12];
    bool has = (link_ability_flags & kAbilities[i].flag) != 0 || (i == 0 && link_item_gloves);
    snprintf(name, sizeof(name), i == 0 ? "%s %d" : "%s", kAbilities[i].name, link_item_gloves + 1);
    Dmap_Fill(cv, cx, cy, cw, 34, has ? 0x2a3040 : kMenu_Slot, 256);
    if (has)
      Dmap_Text(cv, cx + (cw - Dmap_TextWidth(name, kDmap_FontScale)) / 2, cy + 1, name, kDmap_FontScale, kMenu_Text);
  }
  y += 80 + 12;
  Menu_DrawQuest(cv, x, y, w);
  Menu_DrawFinds(cv, x, y + 44 + 64 + 12, w);
}

// The counts that the HUD shows, at the right of the title line.
static void Menu_DrawCounts(DmapCanvas *cv, int left) {
  char keys[16] = "", counts[64], line[112];
  if (link_num_keys != 0xff)
    snprintf(keys, sizeof(keys), "   Keys %d", link_num_keys);
  snprintf(counts, sizeof(counts), "Rupees %d   Bombs %d   Arrows %d%s", link_rupees_actual, link_item_bombs,
           link_num_arrows, keys);
  snprintf(line, sizeof(line), "Life %d%s/%d   Magic %d%%   %s", link_health_current >> 3,
           (link_health_current & 7) ? ".5" : "", link_health_capacity >> 3, link_magic_power * 100 / 128, counts);
  const char *text = Dmap_TextWidth(line, kDmap_FontScale) <= cv->w - kDmap_Side - left ? line : counts;
  Dmap_Text(cv, cv->w - kDmap_Side - Dmap_TextWidth(text, kDmap_FontScale), kDmap_TitleY, text, kDmap_FontScale, kMenu_Text);
}

// An entry in the title line. Up from the highest item of a column goes to them. Returns the x
// where it ends.
static int Menu_DrawEntry(DmapCanvas *cv, int x, int entry, const char *text) {
  if (!Menu_HasEntry(entry))
    return x;
  x += 24;
  int w = Dmap_TextWidth(text, kDmap_FontScale) + 28, h = 16 * kDmap_FontScale + 8, y = kDmap_TitleY - 4;
  Dmap_Fill(cv, x, y, w, h, g_menu_entry == entry ? kMenu_Chosen : kMenu_Slot, 256);
  if (g_menu_entry == entry)
    Menu_Border(cv, x, y, w, h, 3, kDmap_TitleColor);
  Dmap_Text(cv, x + 14, kDmap_TitleY, text, kDmap_FontScale, kMenu_Text);
  return x + w;
}

void ModernMenu_Draw(DmapCanvas *cv) {
  Dmap_Fill(cv, 0, 0, cv->w, cv->h, kDmap_Frame, 256);
  int title_end = Dmap_Text(cv, kDmap_Side, kDmap_TitleY, "Inventory", kDmap_FontScale, kDmap_TitleColor);
  title_end = Menu_DrawEntry(cv, title_end, kEntry_Settings, "Settings");
  title_end = Menu_DrawEntry(cv, title_end, kEntry_Quit, "Save and quit");
  Menu_DrawCounts(cv, title_end + 32);
  int width = kMenu_ItemsW + kMenu_Gap + kMenu_GearW;
  int x = (cv->w - width) / 2, y = kDmap_Top + 8, h = cv->h - kDmap_Top - kDmap_Bottom - 16;
  Menu_DrawItems(cv, x, y, kMenu_ItemsW, h);
  Menu_DrawGear(cv, x + kMenu_ItemsW + kMenu_Gap, y, kMenu_GearW, h);
  char hint[112];
  bool bottle = Menu_CursorItem() == kHudItem_BottleOld;
  snprintf(hint, sizeof(hint), "\5 Choose   %s%s%sStart Close", bottle ? "\1 Bottle   " : "",
           Menu_CanReorder() ? "Hold \4 \5 Move   " : "", sram_progress_indicator ? "Select Save   " : "");
  Dmap_DrawHint(cv, g_menu_entry == kEntry_Settings ? "\1 Open   \5 Back   Start Close"
                    : g_menu_entry == kEntry_Quit ? "\1 Save and go to the title screen   \5 Back   Start Close" : hint);
}
