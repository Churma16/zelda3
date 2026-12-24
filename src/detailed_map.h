// Modern mode: what the detailed world map (detailed_map.c) shares with the detailed dungeon
// map (detailed_dungeon_map.c): the frame that they draw on and the drawing helpers.
#ifndef ZELDA3_DETAILED_MAP_H_
#define ZELDA3_DETAILED_MAP_H_

#include "types.h"

enum {
  kDmap_FontScale = 2,
  kDmap_Top = 16 * kDmap_FontScale + 24,     // the frame above the map space: the title line
  kDmap_Bottom = 16 * kDmap_FontScale + 20,  // below it: the buttons
  kDmap_Side = 24,
  kDmap_TitleY = 12,
  kDmap_Sfx = 16,          // the sound of the mode 7 map opening
  kDmap_Tick = 0x20,       // the menu cursor sound
  kDmap_DpadChar = 5,      // in map text: a drawn d-pad
  kDmap_DpadWidth = 11,
  kDmap_Frame = 0x12161e,  // the frame around the map space
  kDmap_TitleColor = 0xf8e8b0,
};

typedef struct DmapCanvas {
  uint32 *px;
  int pitch, w, h;  // pitch in pixels
  int clip_x0, clip_y0, clip_x1, clip_y1;
} DmapCanvas;

static inline void Dmap_Put(DmapCanvas *cv, int x, int y, uint32 color, int alpha) {
  if (x < cv->clip_x0 || x >= cv->clip_x1 || y < cv->clip_y0 || y >= cv->clip_y1)
    return;
  uint32 *p = &cv->px[y * cv->pitch + x];
  if (alpha >= 256) {
    *p = color;
  } else if (alpha > 0) {
    uint32 d = *p;
    uint32 rb = ((d & 0xff00ff) * (256 - alpha) + (color & 0xff00ff) * alpha) >> 8 & 0xff00ff;
    uint32 g = ((d & 0xff00) * (256 - alpha) + (color & 0xff00) * alpha) >> 8 & 0xff00;
    *p = rb | g;
  }
}

void Dmap_Fill(DmapCanvas *cv, int x, int y, int w, int h, uint32 color, int alpha);
// A disc with soft edges, centered on (cx, cy).
void Dmap_Disc(DmapCanvas *cv, float cx, float cy, float r, uint32 color, int alpha);
// Text in the game's dialogue font. Codes 1-4 are the A, B, X and Y buttons, kDmap_DpadChar a
// d-pad. Returns the x after the text.
int Dmap_Text(DmapCanvas *cv, int x, int y, const char *s, int scale, uint32 color);
int Dmap_TextWidth(const char *s, int scale);
// A picture of letters (see Dmap_PicColor) centered on (cx, cy); |grey| for secrets not found.
void Dmap_Pic(DmapCanvas *cv, const char *const *pic, int cx, int cy, int scale, bool grey, int alpha);
// Text on a dark plate, for counts on the map.
void Dmap_Plate(DmapCanvas *cv, int x, int y, const char *text, int scale, uint32 color);
// A check mark in blocks of |u| pixels, 8 blocks wide, with its top left at (x, y).
void Dmap_CheckMark(DmapCanvas *cv, int x, int y, int u, uint32 color);
// Link's mark: a pulsing green disc with a notch toward where he faces.
void Dmap_LinkMark(DmapCanvas *cv, float sx, float sy, uint32 clock);
// The header's counts of secrets found per group and the percent of all, right-aligned.
void Dmap_DrawCounts(DmapCanvas *cv, int right, int y, const int *found, const int *total);
// The line of buttons at the bottom of the frame.
void Dmap_DrawHint(DmapCanvas *cv, const char *hint);

extern const char *const *const kDmap_GroupPics[];  // kSecretGroups pictures
extern const char *const kDmap_DungeonNames[];      // kSecrets_Dungeons names

// The detailed dungeon map, while detailmap_state is kDetailedMap_Dungeon.
// The view of the dungeon map as it opens: the floor that Link is on.
void DetailedDungeonMap_StartView(void);
void DetailedDungeonMap_Input(int zoom_key);
void DetailedDungeonMap_Draw(DmapCanvas *cv);

// The modern start menu (src/modern_menu.c), while detailmap_state is kDetailedMap_Menu.
bool ModernMenu_HoldsGame(void);
void ModernMenu_Draw(DmapCanvas *cv);
// What the file select screen (src/modern_files.c) shares with it.
int Menu_Direction(void);
void Menu_Tiles(DmapCanvas *cv, int x, int y, const uint16 *entries, int cols, int rows, int unit);
void Menu_SetTiles(const uint16 *tiles);  // for Menu_Tiles, in place of the ones in VRAM (NULL)
void Menu_Border(DmapCanvas *cv, int x, int y, int w, int h, int t, uint32 color);
// Pendant |i| (of 3), or crystal |i| (of 7) once the quest is for those.
bool Menu_QuestIsCrystals(void);
void Menu_QuestIcon(DmapCanvas *cv, int x, int y, int i, int unit);

// The file select screen, while ModernFiles_IsOpen.
void ModernFiles_Draw(DmapCanvas *cv);

#endif  // ZELDA3_DETAILED_MAP_H_
