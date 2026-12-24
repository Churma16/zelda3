// Modern mode: the horizontal item bar (ini key ItemBar).
//
// Hold R in the overworld or a dungeon: a row of item tiles appears.
// Left and right move the highlight. Release R to equip the highlighted item on Y.
// While the bar is open: Y equips at once, X and L assign the item to that
// button (with ItemSwitchLR), and B closes the bar with no change.
//
// All state is in RAM (see features.h), and the logic reads only the joypad
// RAM, so snapshots and replays keep working. The drawing is in the overlay.
#include "modern.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "hud.h"
#include <string.h>

enum {
  // With ItemSwitchLR on, a tap of R still cycles items. Hold R this long to open the bar.
  kItemBar_HoldFrames = 10,
  kItemBar_RepeatDelay = 16,
  kItemBar_RepeatRate = 5,
  kItemBar_MaxItems = 24,

  kItemBarFlag_Armed = 1,       // R went down in player control. Closed bar only.
  kItemBarFlag_Assigned = 2,    // An item was assigned while open, so release does not equip.
  kItemBarFlag_WaitRelease = 4, // A direction was held when the bar opened. Ignore it until released.

  kItemBar_SoundMove = 32,
  // The last tile outdoors with the key Horse: it calls the horse. It is not an item, so no
  // button takes it.
  kItemBar_HorseCall = 0x80,
};

static bool ItemBar_InPlayerControl() {
  return (main_module_index == 7 || main_module_index == 9 || main_module_index == 11) && submodule_index == 0;
}

bool ItemBar_IsOpen() {
  return itembar_state != 0 && (enhanced_features1 & kFeatures1_ItemBar) && ItemBar_InPlayerControl();
}

// Fills |items| with the items Link has, in inventory order. Returns the count.
static int ItemBar_ListItems(uint8 *items) {
  int n = 0, count = Hud_GetItemCount();
  for (int pos = 0; pos < count && n < kItemBar_MaxItems - 1; pos++) {
    uint8 item = Hud_GetItemAtPosition(pos);
    if (Hud_HaveItem(item))
      items[n++] = item;
  }
  if (Horse_CanCall())
    items[n++] = kItemBar_HorseCall;
  return n;
}

// The player chose the tile |item|: Y gets the item, or the horse hears the call.
static void ItemBar_Choose(uint8 item) {
  if (item == kItemBar_HorseCall) {
    Horse_Call();
    return;
  }
  if (item != hud_cur_item)
    sound_effect_2 = kItemBar_SoundMove;
  Hud_EquipItem(item);
}

static int ItemBar_FindItem(const uint8 *items, int n, uint8 item) {
  for (int i = 0; i < n; i++)
    if (items[i] == item)
      return i;
  return 0;
}

static void ItemBar_Close() {
  itembar_state = 0;
  itembar_flags = 0;
  itembar_timer = 0;
}

static void ItemBar_Open() {
  uint8 items[kItemBar_MaxItems];
  int n = ItemBar_ListItems(items);
  if (n == 0)
    return;
  itembar_state = 1;
  itembar_cursor = items[ItemBar_FindItem(items, n, hud_cur_item)];
  itembar_timer = 0;
  itembar_flags = (joypad1H_last & (kJoypadH_Left | kJoypadH_Right)) ? kItemBarFlag_WaitRelease : 0;
}

// Runs in player control, from Hud_HandleItemSwitchInputs.
void ItemBar_PlayerControl() {
  // A press that started before a cutscene or menu does not count.
  bool was_here_last_frame = (uint8)(itembar_last_frame + 1) == frame_counter;
  itembar_last_frame = frame_counter;

  if (filtered_joypad_L & kJoypadL_R) {
    // A new bottle shows in the bar before the menu was opened once.
    Hud_SelectBottle();
    itembar_flags = kItemBarFlag_Armed;
    itembar_timer = 0;
  } else if (!was_here_last_frame) {
    itembar_flags = 0;
  }
  if (!(itembar_flags & kItemBarFlag_Armed))
    return;

  bool tap_cycles = (enhanced_features0 & kFeatures0_SwitchLR) != 0;
  if (!(joypad1L_last & kJoypadL_R)) {
    // R went up before the bar opened: a tap.
    itembar_flags = 0;
    if (tap_cycles)
      Hud_CycleItem(true);
    return;
  }
  if (!tap_cycles || ++itembar_timer >= kItemBar_HoldFrames)
    ItemBar_Open();
}

// Runs once per frame while the bar is open. The game stands still (Modern_HoldsGameLoop).
void ItemBar_Update() {
  uint8 items[kItemBar_MaxItems];
  int n = ItemBar_ListItems(items);
  if (n == 0) {
    ItemBar_Close();
    return;
  }
  int idx = ItemBar_FindItem(items, n, itembar_cursor);

  if (!(joypad1L_last & kJoypadL_R)) {
    if (!(itembar_flags & kItemBarFlag_Assigned))
      ItemBar_Choose(items[idx]);
    ItemBar_Close();
    return;
  }

  if (filtered_joypad_H & kJoypadH_B) {
    ItemBar_Close();
    return;
  }

  uint8 dirs = joypad1H_last & (kJoypadH_Left | kJoypadH_Right);
  if (itembar_flags & kItemBarFlag_WaitRelease) {
    if (dirs)
      dirs = 0;
    else
      itembar_flags &= ~kItemBarFlag_WaitRelease;
  }
  int dir = 0;
  if (dirs && (filtered_joypad_H & dirs)) {
    dir = (filtered_joypad_H & kJoypadH_Left) ? -1 : 1;
    itembar_timer = kItemBar_RepeatDelay;
  } else if (dirs) {
    if (itembar_timer == 0 || --itembar_timer == 0) {
      dir = (dirs & kJoypadH_Left) ? -1 : 1;
      itembar_timer = kItemBar_RepeatRate;
    }
  }
  if (dir != 0 && n > 1) {
    idx = (idx + dir + n) % n;
    sound_effect_2 = kItemBar_SoundMove;
  }
  itembar_cursor = items[idx];

  if (itembar_cursor == kItemBar_HorseCall) {
    // Y calls her at once, and the bar closes.
    if (filtered_joypad_H & kJoypadH_Y) {
      Horse_Call();
      ItemBar_Close();
    }
    return;
  }
  if (filtered_joypad_H & kJoypadH_Y) {
    Hud_EquipItem(itembar_cursor);
    itembar_flags |= kItemBarFlag_Assigned;
    sound_effect_2 = kItemBar_SoundMove;
  }
  if (enhanced_features0 & kFeatures0_SwitchLR) {
    // A press on the item that the button holds frees the button. A free X opens the map
    // again (DidPressButtonForMap).
    if (filtered_joypad_L & kJoypadL_X) {
      hud_cur_item_x = (hud_cur_item_x == itembar_cursor) ? 0 : itembar_cursor;
      itembar_flags |= kItemBarFlag_Assigned;
      sound_effect_2 = kItemBar_SoundMove;
    }
    if ((filtered_joypad_L & kJoypadL_L) && !(enhanced_features1 & kFeatures1_LockOn)) {
      hud_cur_item_l = (hud_cur_item_l == itembar_cursor) ? 0 : itembar_cursor;
      itembar_flags |= kItemBarFlag_Assigned;
      sound_effect_2 = kItemBar_SoundMove;
    }
  }
}

// ---- Drawing (overlay, visual only) ----

enum {
  kCellSize = 20,
  kCellStep = 24,
  kPanelPad = 6,
  kPanelHeight = kCellSize + 2 * kPanelPad + 7,
};

static const uint32 kColorPanel = 0x0c1420;
static const uint32 kColorCell = 0x24344a;
static const uint32 kColorCellBorder = 0x56708c;
static const uint32 kColorHighlight = 0xf8d048;
static const uint32 kColorHighlightCell = 0x4a5c78;

// The highlight slides to its target over a few frames. This is drawing state
// only, so it lives in C and not in game RAM.
static float g_itembar_anim_pos;
static bool g_itembar_was_drawn;

static void ItemBar_DrawItem(OverlayCtx *ctx, int x, int y, uint8 item, bool highlighted) {
  Overlay_FillRect(ctx, x, y, kCellSize, kCellSize, highlighted ? kColorHighlightCell : kColorCell, 224);
  if (highlighted)
    Overlay_FrameRect(ctx, x - 1, y - 1, kCellSize + 2, kCellSize + 2, 2, kColorHighlight, 256);
  else
    Overlay_FrameRect(ctx, x, y, kCellSize, kCellSize, 1, kColorCellBorder, 200);

  if (item == kItemBar_HorseCall) {
    Overlay_FillRect(ctx, x + 2, y + 2, 16, 16, 0x000000, 256);  // black, as behind the item icons
    Horse_DrawIcon(ctx, x + 2, y + 2);
    return;
  }
  const uint16 *tiles = Hud_GetItemIconTiles(item);
  Overlay_DrawBg3Tile(ctx, x + 2, y + 2, tiles[0]);
  Overlay_DrawBg3Tile(ctx, x + 10, y + 2, tiles[1]);
  Overlay_DrawBg3Tile(ctx, x + 2, y + 10, tiles[2]);
  Overlay_DrawBg3Tile(ctx, x + 10, y + 10, tiles[3]);

  // Button letters under the cell: which buttons hold this item.
  char letters[3];
  uint32 colors[3];
  int k = 0;
  if (item == hud_cur_item)
    letters[k] = 'Y', colors[k++] = 0x58d058;
  if (enhanced_features0 & kFeatures0_SwitchLR) {
    if (item == hud_cur_item_x)
      letters[k] = 'X', colors[k++] = 0x6090f8;
    if (item == hud_cur_item_l)
      letters[k] = 'L', colors[k++] = 0xd0d0d0;
  }
  int lx = x + (kCellSize - (k * 4 - 1)) / 2;
  for (int i = 0; i < k; i++)
    Overlay_DrawChar(ctx, lx + i * 4, y + kCellSize + 2, letters[i], colors[i]);
}

// English item names. The hud item number picks the row; some items change name
// with their upgrade level.
const char *ItemBar_GetBottleName(uint8 contents) {
  static const char *const kBottleNames[9] = {
    "BOTTLE", "MUSHROOM", "EMPTY BOTTLE", "RED POTION", "GREEN POTION", "BLUE POTION",
    "FAIRY", "BEE", "GOOD BEE",
  };
  return kBottleNames[contents < 9 ? contents : 0];
}

const char *ItemBar_GetItemName(uint8 item) {
  static const char *const kNames[21] = {
    "", "BOW", "BOOMERANG", "HOOKSHOT", "BOMBS", "MUSHROOM", "FIRE ROD", "ICE ROD",
    "BOMBOS", "ETHER", "QUAKE", "LAMP", "MAGIC HAMMER", "SHOVEL", "BUG NET",
    "BOOK OF MUDORA", "BOTTLE", "CANE OF SOMARIA", "CANE OF BYRNA", "MAGIC CAPE", "MAGIC MIRROR",
  };
  if (item == kItemBar_HorseCall)
    return Horse_CallName();
  if (item == 0 || item > 20)
    return "";
  uint8 level = (&link_item_bow)[item - 1];
  switch (item) {
  case 1: return level >= 3 ? "SILVER BOW" : "BOW";
  case 2: return level >= 2 ? "MAGIC BOOMERANG" : "BOOMERANG";
  case 5: return level >= 2 ? "MAGIC POWDER" : "MUSHROOM";
  case 13: return level >= 2 ? "FLUTE" : "SHOVEL";
  case 16:
    return ItemBar_GetBottleName(link_item_bottle_index ? link_bottle_info[link_item_bottle_index - 1] : 0);
  default: return kNames[item];
  }
}

static void ItemBar_DrawLabel(OverlayCtx *ctx, int center_x, int bottom_y, const char *text) {
  int len = (int)strlen(text);
  if (len == 0)
    return;
  int w = len * 4 + 7, h = 11;
  int x = center_x - w / 2, y = bottom_y - h;
  Overlay_FillRect(ctx, x, y, w, h, kColorPanel, 200);
  Overlay_FrameRect(ctx, x, y, w, h, 1, kColorCellBorder, 160);
  for (int i = 0; i < len; i++)
    Overlay_DrawChar(ctx, x + 4 + i * 4, y + 3, text[i], 0xf8f0d8);
}

void ItemBar_Draw(OverlayCtx *ctx) {
  uint8 items[kItemBar_MaxItems];
  int n = ItemBar_ListItems(items);
  if (n == 0)
    return;
  int idx = ItemBar_FindItem(items, n, itembar_cursor);

  // How many cells fit. Use an odd number so the carousel has a center.
  int fit = (ctx->width - 24 - 2 * kPanelPad) / kCellStep;
  if (fit > 13)
    fit = 13;
  fit -= !(fit & 1);
  bool carousel = n > fit;
  int visible = carousel ? fit : n;

  // Slide the highlight toward the cursor, the short way around.
  if (!g_itembar_was_drawn)
    g_itembar_anim_pos = (float)idx;
  float diff = idx - g_itembar_anim_pos;
  if (carousel) {
    while (diff > n * 0.5f) diff -= n;
    while (diff < -n * 0.5f) diff += n;
  }
  g_itembar_anim_pos += (diff > 0.02f || diff < -0.02f) ? diff * 0.5f : diff;
  if (g_itembar_anim_pos < 0) g_itembar_anim_pos += n;
  if (g_itembar_anim_pos >= n) g_itembar_anim_pos -= n;
  g_itembar_was_drawn = true;

  int panel_w = visible * kCellStep - (kCellStep - kCellSize) + 2 * kPanelPad;
  int panel_x = (ctx->width - panel_w) / 2;
  int panel_y = ctx->height - kPanelHeight - 12;
  Overlay_FillRect(ctx, panel_x, panel_y, panel_w, kPanelHeight, kColorPanel, 200);
  Overlay_FrameRect(ctx, panel_x, panel_y, panel_w, kPanelHeight, 1, kColorCellBorder, 160);

  int cell_y = panel_y + kPanelPad;
  int first_x = panel_x + kPanelPad;
  if (!carousel) {
    for (int i = 0; i < n; i++)
      ItemBar_DrawItem(ctx, first_x + i * kCellStep, cell_y, items[i], false);
    // The sliding highlight frame, then the highlighted item on top.
    int hx = first_x + (int)(g_itembar_anim_pos * kCellStep + 0.5f);
    Overlay_FrameRect(ctx, hx - 1, cell_y - 1, kCellSize + 2, kCellSize + 2, 2, kColorHighlight, 256);
    if (hx == first_x + idx * kCellStep)
      ItemBar_DrawItem(ctx, hx, cell_y, items[idx], true);
  } else {
    // The highlighted item stays in the center and the row slides under it.
    int center_x = first_x + (visible / 2) * kCellStep;
    int base = (int)g_itembar_anim_pos;
    float frac = g_itembar_anim_pos - base;
    ctx->clip_x0 = panel_x + 1;
    ctx->clip_x1 = panel_x + panel_w - 1;
    for (int k = -(visible / 2) - 1; k <= visible / 2 + 1; k++) {
      int i = ((base + k) % n + n) % n;
      int x = center_x + (int)((k - frac) * kCellStep + (k - frac < 0 ? -0.5f : 0.5f));
      ItemBar_DrawItem(ctx, x, cell_y, items[i], false);
    }
    ctx->clip_x0 = 0;
    ctx->clip_x1 = ctx->width;
    if (frac == 0 && base == idx)
      ItemBar_DrawItem(ctx, center_x, cell_y, items[idx], true);
    else
      Overlay_FrameRect(ctx, center_x - 1, cell_y - 1, kCellSize + 2, kCellSize + 2, 2, kColorHighlight, 256);
  }
  ItemBar_DrawLabel(ctx, ctx->width / 2, panel_y - 2, ItemBar_GetItemName(items[idx]));
}

// Called by the overlay each frame the bar is not drawn, so the next open starts fresh.
void ItemBar_ResetDrawing() {
  g_itembar_was_drawn = false;
}
