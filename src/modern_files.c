// Modern mode: the file select screen (key ModernMenu, Q-20 in docs/modern-tracker.md).
// It draws in place of the game's screens for choosing, copying, erasing and naming a file
// (modules 1 to 4), on the whole frame at 4 times the SNES resolution, as the maps do. The
// game's modules still run and do the work on the save. This file moves their cursor, passes
// them A when the player chooses, and draws what they show.
// What the original save does not hold (play time, the date, the secrets found, the place) is
// in unused bytes of the save itself, so it goes with a copy, a snapshot and the save sync.
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "modern.h"
#include "detailed_map.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"
#include "hud.h"
#include "load_gfx.h"
#include "messaging.h"
#include "misc.h"
#include "modern_slot.h"
#include "secrets.h"
#include "select_file.h"
#include "snes/ppu.h"

// In the save block (g_ram+0xF000, 0x500 bytes): the original uses nothing from 0x407 to 0x4FD.
typedef struct SaveInfo {
  uint32 frames;    // of play, 60 a second
  uint32 saved_at;  // Unix time, 0 before the first save
  uint16 secrets_found, secrets_total;
  uint8 place;      // kPlace_*
  uint8 from_start;  // |frames| has counted since the quest began
} SaveInfo;
#define save_info ((SaveInfo *)(g_ram + 0xF410))

enum { kPlace_None, kPlace_Dungeon, kPlace_LightWorld = 0x80, kPlace_DarkWorld };  // kPlace_Dungeon + n

#define files_cursor g_ram[0xc8]                // selectfile_R16
#define files_copy_to (g_ram[0xca] >> 1)        // selectfile_R18
#define files_copy_from (g_ram[0xcc] >> 1)      // selectfile_R20

enum {
  kFiles_None,  // the game loads a screen
  kFiles_List,
  kFiles_CopyFrom,
  kFiles_CopyTo,
  kFiles_CopyAsk,
  kFiles_Erase,
  kFiles_EraseAsk,
  kFiles_Name,

  kFiles_NameLen = 6,
  kFiles_KeyCols = 13,
  kFiles_KeyRows = 6,

  kFiles_Gap = 12,
  kFiles_ButtonH = 52,
  kFiles_ButtonW = 300,
  kFiles_MaxW = 1544,
  kFiles_Portrait = 176,
  kFiles_NameW = 320,
  kFiles_LineH = 38,
  kFiles_Panel = 0x0a0d12,
  kFiles_Slot = 0x161b24,
  kFiles_Chosen = 0x26314a,
  kFiles_Gold = 0xc8a050,
  kFiles_Edge = 0x3a3528,
  kFiles_Text = 0xe0e0e0,
  kFiles_Dim = 0x808890,
};

// The dialogue font's order (Text_FilterPlayerNameCharacters gives an index in it).
static const char kFiles_Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!?-.,";
// The keys of the name screen: _ is the space, < erases, > is Done. A run is one wide key.
static const char kFiles_Keys[kFiles_KeyRows][kFiles_KeyCols + 1] = {
  "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789-.,", "!?___<<<<>>>>",
};

static int g_files_screen;  // the last screen drawn: it stays while the game loads the next
static int g_files_at;      // and its cursor
static int g_files_fade;    // 0 (black) to 16
static int g_files_row, g_files_col, g_files_len;  // the name screen

static int Files_Screen(void) {
  static const uint8 kScreens[4][6] = {
    { 0, 0, 0, 0, 0, kFiles_List },
    { 0, 0, 0, kFiles_CopyFrom, kFiles_CopyTo, kFiles_CopyAsk },
    { 0, 0, 0, kFiles_Erase, kFiles_EraseAsk, 0 },
    { 0, 0, 0, kFiles_Name, 0, 0 },
  };
  int m = main_module_index - 1;
  return (unsigned)m < 4 && submodule_index < 6 ? kScreens[m][submodule_index] : kFiles_None;
}

bool ModernFiles_IsOpen(void) {
  return (enhanced_features1 & kFeatures1_ModernMenu) && main_module_index >= 1 && main_module_index <= 4;
}

static uint8 *Files_Sram(int k) {
  return g_zenv.sram + k * 0x500;
}

static bool Files_Used(int k) {
  return WORD(Files_Sram(k)[0x3e5]) == 0x55aa;
}

static bool Files_AnyUsed(void) {
  return Files_Used(0) || Files_Used(1) || Files_Used(2);
}

// The file that entry |i| of the "copy to" screen names: the two that are not the source.
static int Files_CopyTarget(int i) {
  return i + (i >= files_copy_from);
}

static void Files_Name(int k, char *name) {
  int len = 0;
  for (int i = 0; i < kFiles_NameLen; i++) {
    uint16 v = WORD(Files_Sram(k)[kSrmOffs_Name + i * 2]);
    uint8 c = Text_FilterPlayerNameCharacters((v & 0xf) | (v >> 1 & 0xf0));
    name[i] = c < sizeof(kFiles_Chars) - 1 ? kFiles_Chars[c] : ' ';
    if (name[i] != ' ')
      len = i + 1;
  }
  name[len] = 0;
}

// ---- Input

static void Files_Move(int screen, int dir) {
  static const uint8 kEntries[] = { 0, 5, 4, 3, 2, 4, 2 };
  int n = kEntries[screen], i = files_cursor;
  if (screen == kFiles_List) {  // three files, then a row with Copy and Erase
    if (dir < 2) {
      i = IntMin(i, 3);
      do
        i = (i + (dir ? 1 : 3)) & 3;
      while (i == 3 && !Files_AnyUsed());
    } else if (i >= 3) {
      i = 7 - i;
    }
  } else {
    bool files = screen == kFiles_CopyFrom || screen == kFiles_Erase;
    do
      i = (i + (dir & 1 ? 1 : n - 1)) % n;
    while (files && i < 3 && !Files_Used(i));
  }
  if (i != files_cursor)
    files_cursor = i, sound_effect_2 = kDmap_Tick;
}

static void Files_Back(void) {
  ReturnToFileSelect();
  irq_flag = 0xff;  // as when a name is done
  sound_effect_1 = 0x2c;
}

static void Files_SetNameChar(int i, char c) {
  int t = c == ' ' ? 0x59 : (int)(strchr(kFiles_Chars, c) - kFiles_Chars);
  // The game's name screen has glyphs of its own for these.
  t = c == 'I' ? 0x5f : c == 'i' ? 0x60 : c == '!' ? 0x61 : c >= '0' && c <= '9' ? t + 0x42 : t;
  WORD(Files_Sram(files_cursor)[kSrmOffs_Name + i * 2]) = (t & 0xf0) * 2 + (t & 0xf);
}

// Returns true when the name is done.
static bool Files_NameInput(int dir, bool a, bool b, bool start) {
  const char *row = kFiles_Keys[g_files_row];
  char key = row[g_files_col];
  if (dir >= 0) {
    if (dir < 2) {
      g_files_row = (g_files_row + (dir ? 1 : kFiles_KeyRows - 1)) % kFiles_KeyRows;
    } else {
      do
        g_files_col = (g_files_col + (dir == 3 ? 1 : kFiles_KeyCols - 1)) % kFiles_KeyCols;
      while (row[g_files_col] == key);
    }
    sound_effect_2 = kDmap_Tick;
  }
  if (b && !g_files_len) {
    Files_Back();
  } else if (b || (a && key == '<')) {
    if (g_files_len)
      Files_SetNameChar(--g_files_len, ' '), sound_effect_2 = kDmap_Tick;
  } else if (a && key != '>') {
    if (g_files_len < kFiles_NameLen)
      Files_SetNameChar(g_files_len++, key == '_' ? ' ' : key), sound_effect_1 = 0x2b;
    else
      sound_effect_1 = 0x3c;
  }
  return start || (a && key == '>');
}

void ModernFiles_BeforeFrame(void) {
  if (!ModernFiles_IsOpen()) {
    g_files_fade = 0;
    return;
  }
  int screen = Files_Screen(), dir = Menu_Direction();
  if (screen == kFiles_None)
    return;
  bool a = (filtered_joypad_L & kJoypadL_A) != 0, start = (filtered_joypad_H & kJoypadH_Start) != 0;
  bool b = (filtered_joypad_H & kJoypadH_B) != 0;
  // The game's screen sees only what is passed on here: it takes B, X and Y as a choice.
  filtered_joypad_H = filtered_joypad_L = 0;
  joypad1H_last &= ~kJoypadH_AnyDir;
  if (screen == kFiles_Name) {
    if (Files_NameInput(dir, a, b, start))
      filtered_joypad_H = kJoypadH_Start;
    return;
  }
  if (dir >= 0)
    Files_Move(screen, dir);
  if (b && screen != kFiles_List)
    Files_Back();
  else if (a || start)
    filtered_joypad_L = kJoypadL_A;
}

void ModernFiles_AfterFrame(void) {
  if (!(enhanced_features1 & kFeatures1_ModernMenu))
    return;
  if (main_module_index > 5 && main_module_index < 20) {  // play, not the title or the story
    if (!save_info->frames)
      save_info->from_start = !sram_progress_indicator && !link_sword_type;
    save_info->frames++;
  }
  int screen = Files_Screen();
  if (screen == kFiles_None)
    return;
  if (screen != g_files_screen || !g_files_fade) {
    // A question about a file that would be lost starts on Cancel.
    if (screen == kFiles_EraseAsk || (screen == kFiles_CopyAsk && Files_Used(files_copy_to)))
      files_cursor = 1;
    g_files_row = g_files_col = g_files_len = 0;
  }
  g_files_screen = screen;
  g_files_at = files_cursor;
  g_files_fade = IntMin(g_files_fade + 1, 16);
}

void ModernFiles_OnSave(void) {
  if (!(enhanced_features1 & kFeatures1_ModernMenu))
    return;
  save_info->saved_at = (uint32)time(NULL);
  save_info->place = player_is_indoors && (uint8)cur_palace_index_x2 != 0xff
                         ? kPlace_Dungeon + ((uint8)cur_palace_index_x2 >> 1)
                         : (BYTE(overworld_screen_index) & 0x40) ? kPlace_DarkWorld : kPlace_LightWorld;
  // The secrets are complete only with a feature on that records them.
  if (Secrets_InUse()) {
    int n = Secrets_Count(), found = 0;
    for (int i = 0; i < n; i++)
      found += Secrets_IsFound(i);
    save_info->secrets_found = found, save_info->secrets_total = n;
  }
}

// ---- Drawing

// The HUD's tiles as they are in play. The file select screens have the text font there.
static const uint16 *Files_HudTiles(void) {
  static uint16 tiles[0xc00];
  static bool loaded;
  if (!loaded) {
    static const uint8 kPacks[3] = { 0x6a, 0x6b, 0x69 };  // as LoadDefaultGraphics
    uint8 buf[0x1000];
    for (int i = 0; i < 3; i++) {
      Decomp_spr(buf, kPacks[i]);
      memcpy(tiles + i * 0x400, buf, 0x800);
    }
    loaded = true;
  }
  return tiles;
}

static uint8 Files_Pixel(const uint16 *t, int x, int y) {
  int b = 7 - x;
  return (t[y] >> b & 1) | (t[y] >> (b + 8) & 1) << 1 | (t[y + 8] >> b & 1) << 2 | (t[y + 8] >> (b + 8) & 1) << 3;
}

// The stones of the game's own file select, dark, over the whole frame.
static void Files_DrawGround(DmapCanvas *cv) {
  static const uint16 kTiles[4] = { 0x3581, 0x3582, 0x3591, 0x3592 };
  Ppu *ppu = g_zenv.ppu;
  uint32 color[16][16];
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      uint16 entry = kTiles[(y >> 3) * 2 + (x >> 3)];
      const uint16 *t = &ppu->vram[(ppu->bgLayer[0].tileAdr + (entry & 0x3ff) * 16) & 0x7fff];
      uint32 c = Overlay_CgramToXrgb(ppu->cgram[(entry >> 10 & 7) * 16 + Files_Pixel(t, x & 7, y & 7)]);
      color[y][x] = (c >> 2 & 0x3f3f3f) + (kDmap_Frame >> 1 & 0x7f7f7f);
    }
  }
  for (int y = 0; y < cv->h; y++)
    for (int x = 0; x < cv->w; x++)
      cv->px[y * cv->pitch + x] = color[y >> 2 & 15][x >> 2 & 15];
}

// A sprite of |n| x |n| tiles from the PPU's sprite memory.
static void Files_DrawSprite(DmapCanvas *cv, int x, int y, int ch, int flags, int n, int unit) {
  Ppu *ppu = g_zenv.ppu;
  for (int py = 0; py < n * 8; py++) {
    for (int px = 0; px < n * 8; px++) {
      int sx = (flags & 0x40) ? n * 8 - 1 - px : px;
      const uint16 *t = &ppu->vram[(ppu->objTileAdr1 + (ch + (sx >> 3) + (py >> 3) * 16) * 16) & 0x7fff];
      int v = Files_Pixel(t, sx & 7, py & 7);
      if (v)
        Dmap_Fill(cv, x + px * unit, y + py * unit, unit, unit,
                  Overlay_CgramToXrgb(ppu->cgram[0x80 + (flags >> 1 & 7) * 16 + v]), 256);
    }
  }
}

// Link as the game's screen shows him: with his sword, shield, mail and gloves
// (SelectFile_Func5_DrawOams).
static void Files_DrawLink(DmapCanvas *cv, int k, int x, int y, int unit) {
  static const uint8 kShields[4] = { 0, 0xc4, 0xca, 0xe0 };
  int sword = IntMin(link_sword_type, 4), shield = IntMin(link_shield_type, 3), pal = k * 4;
  Files_DrawSprite(cv, x, y + 8 * unit, 2, pal | 0x40, 2, unit);
  Files_DrawSprite(cv, x, y, 0, pal, 2, unit);
  if (shield)
    Files_DrawSprite(cv, x - 5 * unit, y + 10 * unit, kShields[shield], pal + 2, 2, unit);
  for (int i = 0; sword && i < 2; i++)
    Files_DrawSprite(cv, x + 12 * unit, y + (i * 8 - 5) * unit, (sword == 1 ? 0x85 : 0xa1) + i * 16, pal + 2, 1, unit);
}

// What the player does next.
static const char *Files_Quest(void) {
  if (death_var2 != 0xffff)
    return "Quest complete";
  if (sram_progress_indicator < 2)
    return "Rescue Princess Zelda";
  if (sram_progress_indicator == 2)
    return link_sword_type >= 2 ? "Climb Hyrule Castle Tower"
           : (link_which_pendants & 7) == 7 ? "Take the Master Sword" : "Find the three pendants";
  return (link_has_crystals & 0x7f) != 0x7f ? "Free the seven maidens"
         : (save_ow_event_info[0x5b] & 0x20) ? "Defeat Ganon" : "Climb Ganon's Tower";
}

static int Files_DrawStat(DmapCanvas *cv, int x, int y, const char *label, const char *value) {
  Dmap_Text(cv, x, y, label, kDmap_FontScale, kFiles_Dim);
  Dmap_Text(cv, x + 104, y, value, kDmap_FontScale, kFiles_Text);
  return y + kFiles_LineH;
}

// A file from before this screen has no date, time or secrets: those lines are not there.
static void Files_DrawStats(DmapCanvas *cv, int x, int y, int h) {
  static const char kMonths[12][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  char s[48];
  time_t at = save_info->saved_at, now = time(NULL);
  int minutes = save_info->frames / 3600, found = save_info->secrets_found, total = save_info->secrets_total;
  struct tm *t = at ? localtime(&at) : NULL;
  y += (h - kFiles_LineH * (2 + (t != NULL) + (minutes != 0) + (total != 0))) / 2;
  if (t) {
    if (now - at < 300 * 86400)
      snprintf(s, sizeof(s), "%s %d, %d:%.2d %s", kMonths[t->tm_mon], t->tm_mday, (t->tm_hour + 11) % 12 + 1, t->tm_min,
               t->tm_hour < 12 ? "AM" : "PM");
    else
      snprintf(s, sizeof(s), "%s %d, %d", kMonths[t->tm_mon], t->tm_mday, t->tm_year + 1900);
    y = Files_DrawStat(cv, x, y, "Saved", s);
  }
  if (minutes) {
    snprintf(s, sizeof(s), "%s%d:%.2d", save_info->from_start ? "" : "over ", minutes / 60, minutes % 60);
    y = Files_DrawStat(cv, x, y, "Played", s);
  }
  if (total) {
    snprintf(s, sizeof(s), "%d%% (%d/%d)", found * 100 / total, found, total);
    y = Files_DrawStat(cv, x, y, "Secrets", s);
  }
  snprintf(s, sizeof(s), "%d", link_rupees_actual);
  y = Files_DrawStat(cv, x, y, "Rupees", s);
  int deaths = death_var2;
  if (deaths == 0xffff) {  // the game adds them up only at the end of the quest
    deaths = death_save_counter;
    for (int i = 0; i < 14; i++)
      deaths += deaths_per_palace[i];
  }
  snprintf(s, sizeof(s), "%d", deaths);
  Files_DrawStat(cv, x, y, "Deaths", s);
}

static void Files_DrawIcon(DmapCanvas *cv, int x, int y, const uint16 *icon, int unit) {
  Dmap_Fill(cv, x, y, 16 * unit, 16 * unit, kFiles_Slot, 256);
  if (icon)
    Menu_Tiles(cv, x, y, icon, 2, 2, unit);
}

// The items, then what Link wears, then the pendants or crystals.
static void Files_DrawItems(DmapCanvas *cv, int x, int y, int unit) {
  int step = 16 * unit + 6;
  Hud_SelectBottle();
  for (int i = 0; i < 20; i++) {
    int item = i + 1;
    Files_DrawIcon(cv, x + i % 10 * step, y + i / 10 * step, Hud_HaveItem(item) ? Hud_GetItemIconTiles(item) : NULL, unit);
  }
  y += step * 2 + 10;
  const uint8 gear[4] = { link_item_gloves, link_item_boots, link_item_flippers, link_item_moon_pearl };
  for (int i = 0; i < 4; i++)  // kMenu_IconGloves and on, a level is 4 entries
    Files_DrawIcon(cv, x + i * step, y, gear[i] ? Hud_GetItemBoxPtr(20 + i) + gear[i] * 4 : NULL, unit);
  bool crystals = Menu_QuestIsCrystals();
  x += 4 * step + 14;
  for (int i = 0; i < (crystals ? 7 : 3); i++)
    Menu_QuestIcon(cv, crystals ? x - 3 * unit + i * 15 * unit : x + i * step, y + (crystals ? 4 * unit : 0), i, unit);
}

static void Files_DrawCard(DmapCanvas *cv, int k, int x, int y, int w, int h, bool chosen, bool on, bool source) {
  Dmap_Fill(cv, x, y, w, h, chosen ? kFiles_Chosen : kFiles_Panel, chosen ? 250 : 225);
  Menu_Border(cv, x, y, w, h, chosen ? 4 : 2, chosen ? kDmap_TitleColor : kFiles_Edge);
  Dmap_Fill(cv, x + 14, y + 14, kFiles_Portrait, h - 28, kFiles_Slot, 256);
  char s[8];
  snprintf(s, sizeof(s), "%d", k + 1);
  Dmap_Text(cv, x + 26, y + 18, s, kDmap_FontScale, kFiles_Gold);
  int ax = x + kFiles_Portrait + 40;
  if (!Files_Used(k)) {
    Dmap_Text(cv, ax, y + h / 2 - 48, g_files_screen == kFiles_List ? "New game" : "Empty", 4, kFiles_Dim);
    Dmap_Text(cv, ax, y + h / 2 + 18, "This file is empty", kDmap_FontScale, kFiles_Dim);
  } else {
    // The HUD's helpers and the names in variables.h read the save block: it holds this file
    // while the card is drawn.
    static uint8 play[0x500];
    memcpy(play, save_dung_info, sizeof(play));
    memcpy(save_dung_info, Files_Sram(k), sizeof(play));
    char name[kFiles_NameLen + 1];
    Files_Name(k, name);
    Files_DrawLink(cv, k, x + 14 + (kFiles_Portrait - 25 * 6) / 2 + 5 * 6, y + (h - 31 * 6) / 2 + 5 * 6, 6);
    Dmap_Text(cv, ax, y + 10, name, 4, kDmap_TitleColor);
    Dmap_Text(cv, ax, y + 78, Files_Quest(), kDmap_FontScale, kFiles_Gold);
    static const uint16 kHeart = 0x24a0;
    for (int i = 0; i < IntMin(link_health_capacity >> 3, 20); i++)
      Menu_Tiles(cv, ax + i % 10 * 30, y + 120 + i / 10 * 30, &kHeart, 1, 1, 3);
    int place = save_info->place;
    const char *where = place == kPlace_LightWorld ? "Light World" : place == kPlace_DarkWorld ? "Dark World"
                        : place >= kPlace_Dungeon && place < kPlace_Dungeon + kSecrets_Dungeons
                            ? kDmap_DungeonNames[place - kPlace_Dungeon] : "";
    Dmap_Text(cv, ax, y + 184, where, kDmap_FontScale, kFiles_Text);
    int unit = w >= 1460 ? 3 : w >= 1230 ? 2 : 0, bx = ax + kFiles_NameW;
    if (unit)
      Files_DrawItems(cv, bx, y + (h - (16 * unit + 6) * 3 - 4) / 2, unit);
    Files_DrawStats(cv, bx + (unit ? (16 * unit + 6) * 10 + 22 : 0), y, h);
    memcpy(save_dung_info, play, sizeof(play));
  }
  if (!on)
    Dmap_Fill(cv, x, y, w, h, kDmap_Frame, 150);
  if (source) {
    Dmap_Fill(cv, x + 14, y + h - 14 - 40, kFiles_Portrait, 40, 0x5a4820, 256);
    Dmap_Text(cv, x + 14 + (kFiles_Portrait - Dmap_TextWidth("Copy this", kDmap_FontScale)) / 2, y + h - 14 - 36, "Copy this",
              kDmap_FontScale, kDmap_TitleColor);
  }
}

static void Files_DrawButton(DmapCanvas *cv, int x, int y, const char *text, bool chosen, bool on) {
  Dmap_Fill(cv, x, y, kFiles_ButtonW, kFiles_ButtonH, chosen ? kFiles_Chosen : kFiles_Panel, 240);
  Menu_Border(cv, x, y, kFiles_ButtonW, kFiles_ButtonH, chosen ? 4 : 2, chosen ? kDmap_TitleColor : kFiles_Edge);
  Dmap_Text(cv, x + (kFiles_ButtonW - Dmap_TextWidth(text, kDmap_FontScale)) / 2, y + 10, text, kDmap_FontScale,
            on ? kFiles_Text : 0x505860);
}

static void Files_DrawAsk(DmapCanvas *cv, const char *title, const char *line, const char *yes) {
  int w = 760, h = 270, x = (cv->w - w) / 2, y = (cv->h - h) / 2;
  Dmap_Fill(cv, 0, 0, cv->w, cv->h, 0, 150);
  Dmap_Fill(cv, x, y, w, h, kFiles_Panel, 256);
  Menu_Border(cv, x, y, w, h, 3, kFiles_Gold);
  Dmap_Text(cv, x + (w - Dmap_TextWidth(title, 3)) / 2, y + 30, title, 3, kDmap_TitleColor);
  Dmap_Text(cv, x + (w - Dmap_TextWidth(line, kDmap_FontScale)) / 2, y + 102, line, kDmap_FontScale, kFiles_Text);
  int bx = (cv->w - kFiles_ButtonW * 2 - 20) / 2, by = y + h - kFiles_ButtonH - 30;
  Files_DrawButton(cv, bx, by, yes, g_files_at == 0, true);
  Files_DrawButton(cv, bx + kFiles_ButtonW + 20, by, "Cancel", g_files_at == 1, true);
}

static void Files_DrawNameScreen(DmapCanvas *cv) {
  int kw = 64, kh = 60, gap = 4, w = kFiles_KeyCols * kw - gap + 48, x = (cv->w - w) / 2;
  int h = 120 + 40 + kFiles_KeyRows * kh + 20, y = kDmap_Top + (cv->h - kDmap_Top - kDmap_Bottom - h) / 2;
  Dmap_Fill(cv, x, y, w, h, kFiles_Panel, 235);
  Menu_Border(cv, x, y, w, h, 2, kFiles_Edge);
  char name[kFiles_NameLen + 1];
  Files_Name(g_files_at, name);
  int cw = 80, nx = (cv->w - kFiles_NameLen * cw) / 2;
  for (int i = 0; i < kFiles_NameLen; i++) {
    char c[2] = { i < (int)strlen(name) ? name[i] : 0 };
    bool here = i == g_files_len;
    Dmap_Fill(cv, nx + i * cw + 4, y + 26, cw - 8, 100, here ? kFiles_Chosen : kFiles_Slot, 256);
    Dmap_Fill(cv, nx + i * cw + 4, y + 122, cw - 8, 4, here ? kDmap_TitleColor : kFiles_Gold, 256);
    Dmap_Text(cv, nx + i * cw + (cw - Dmap_TextWidth(c, 5)) / 2, y + 38, c, 5, kDmap_TitleColor);
  }
  for (int row = 0; row < kFiles_KeyRows; row++) {
    const char *keys = kFiles_Keys[row];
    for (int col = 0, n; col < kFiles_KeyCols; col += n) {
      for (n = 1; keys[col + n] == keys[col]; n++) {}
      bool chosen = row == g_files_row && g_files_col >= col && g_files_col < col + n;
      const char one[2] = { keys[col] };
      const char *label = one[0] == '_' ? "Space" : one[0] == '<' ? "Erase" : one[0] == '>' ? "Done" : one;
      int kx = x + 24 + col * kw, ky = y + 156 + row * kh, scale = n > 1 ? kDmap_FontScale : 3;
      Dmap_Fill(cv, kx, ky, n * kw - gap, kh - gap, chosen ? 0x46608c : 0x222834, 256);
      if (chosen)
        Menu_Border(cv, kx, ky, n * kw - gap, kh - gap, 4, kDmap_TitleColor);
      Dmap_Text(cv, kx + (n * kw - gap - Dmap_TextWidth(label, scale)) / 2, ky + (kh - gap - 14 * scale) / 2, label, scale,
                chosen ? 0xffffff : kFiles_Text);
    }
  }
}

void ModernFiles_Draw(DmapCanvas *cv) {
  if (!g_files_fade) {
    Dmap_Fill(cv, 0, 0, cv->w, cv->h, 0, 256);
    return;
  }
  Menu_SetTiles(Files_HudTiles());
  Files_DrawGround(cv);
  Dmap_Fill(cv, 0, 0, cv->w, kDmap_Top - 6, kDmap_Frame, 220);
  Dmap_Fill(cv, 0, cv->h - kDmap_Bottom + 4, cv->w, kDmap_Bottom - 4, kDmap_Frame, 220);
  int screen = g_files_screen, at = g_files_at;
  char title[48], line[64], name[kFiles_NameLen + 1], other[kFiles_NameLen + 1];
  strcpy(title, "Choose a file");
  const char *hint = "\5 Choose   \1 OK   \2 Back";
  if (screen == kFiles_List)
    hint = "\5 Choose   \1 OK";
  else if (screen == kFiles_CopyFrom)
    strcpy(title, "Copy: which file?");
  else if (screen == kFiles_Erase || screen == kFiles_EraseAsk)
    strcpy(title, "Erase: which file?");
  else if (screen == kFiles_Name)
    snprintf(title, sizeof(title), "File %d: what is your name?", at + 1), hint = "\5 Move   \1 Type   \2 Erase   Start Done";
  else
    Files_Name(files_copy_from, name), snprintf(title, sizeof(title), "Copy %s: to which file?", name);
  Dmap_Text(cv, kDmap_Side, kDmap_TitleY, title, kDmap_FontScale, kDmap_TitleColor);
  if (screen == kFiles_Name) {
    Files_DrawNameScreen(cv);
  } else {
    int w = IntMin(cv->w - 2 * kDmap_Side, kFiles_MaxW), x = (cv->w - w) / 2, y = kDmap_Top;
    int h = (cv->h - kDmap_Top - kDmap_Bottom - kFiles_ButtonH - 3 * kFiles_Gap) / 3;
    bool copying = screen == kFiles_CopyTo || screen == kFiles_CopyAsk;
    int from = files_copy_from;
    int chosen = screen == kFiles_CopyTo ? (at < 2 ? Files_CopyTarget(at) : 3) : screen == kFiles_CopyAsk ? files_copy_to
                 : screen == kFiles_EraseAsk ? subsubmodule_index : at;
    for (int k = 0; k < 3; k++, y += h + kFiles_Gap)
      Files_DrawCard(cv, k, x, y, w, h, k == chosen, copying ? k != from : screen == kFiles_List || Files_Used(k),
                     copying && k == from);
    if (screen == kFiles_List) {
      x = (cv->w - kFiles_ButtonW * 2 - 20) / 2;
      Files_DrawButton(cv, x, y, "Copy a file", at == 3, Files_AnyUsed());
      Files_DrawButton(cv, x + kFiles_ButtonW + 20, y, "Erase a file", at == 4, Files_AnyUsed());
    } else {
      Files_DrawButton(cv, (cv->w - kFiles_ButtonW) / 2, y, "Cancel", chosen == 3, true);
    }
    if (screen == kFiles_CopyAsk) {
      snprintf(title, sizeof(title), "Copy %s to file %d?", name, files_copy_to + 1);
      Files_Name(files_copy_to, other);
      if (Files_Used(files_copy_to))
        snprintf(line, sizeof(line), "This replaces %s. You cannot undo it.", other);
      else
        snprintf(line, sizeof(line), "File %d is empty.", files_copy_to + 1);
      Files_DrawAsk(cv, title, line, "Copy");
    } else if (screen == kFiles_EraseAsk) {
      Files_Name(subsubmodule_index, name);
      snprintf(title, sizeof(title), "Erase %s?", name);
      Files_DrawAsk(cv, title, "The file is lost. You cannot undo it.", "Erase");
    }
  }
  Menu_SetTiles(NULL);
  Dmap_DrawHint(cv, hint);
  if (g_files_fade < 16)
    Dmap_Fill(cv, 0, 0, cv->w, cv->h, 0, 256 - g_files_fade * 16);
}
