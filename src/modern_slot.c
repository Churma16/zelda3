// Modern mode: data of the modern features for each save slot (A7 in docs/modern-tracker.md).
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "modern_slot.h"
#include "secrets.h"
#include "zelda_rtl.h"
#include "variables.h"
#include "features.h"

enum { kModernSlot_Magic = 0x31534d5a, kModernSlot_Version = 1 };  // "ZMS1"

typedef struct ModernSlotHeader {
  uint32 magic, version, secrets_bytes, data_bytes;
} ModernSlotHeader;

static ModernSlotData g_modern_slot;
static int g_modern_slot_loaded = -1;
static uint32 g_modern_slot_generation;
static bool g_modern_slot_files = true;

ModernSlotData *ModernSlot_Data(void) {
  return &g_modern_slot;
}

void ModernSlot_SetFileAccess(bool on) {
  g_modern_slot_files = on;
}

static bool ModernSlot_InUse(void) {
  return (enhanced_features1 &
          (kFeatures1_SecretDetector | kFeatures1_DetailedMap | kFeatures1_DarkWorldBird |
           kFeatures1_Horse)) != 0;
}

// The slot that the game plays from, 0 to 2, or -1 before a file is chosen.
static int ModernSlot_Current(void) {
  int v = srm_var1;
  return v == 2 || v == 4 || v == 6 ? (v >> 1) - 1 : -1;
}

static void ModernSlot_Path(char *buf, size_t size, int slot) {
  snprintf(buf, size, "saves/modern-slot%d.dat", slot + 1);
}

static void ModernSlot_Clear(void) {
  memset(&g_modern_slot, 0, sizeof(g_modern_slot));
  memset(Secrets_FoundBits(), 0, kSecrets_FoundBytes);
}

uint32 ModernSlot_Generation(void) {
  return g_modern_slot_generation;
}

static void ModernSlot_Load(int slot) {
  ModernSlot_Clear();
  g_modern_slot_loaded = slot;
  g_modern_slot_generation++;
  if (slot < 0 || !g_modern_slot_files)
    return;
  char path[64];
  ModernSlot_Path(path, sizeof(path), slot);
  FILE *f = fopen(path, "rb");
  if (!f)
    return;
  ModernSlotHeader h;
  uint8 found[kSecrets_FoundBytes];
  // A file from before the last fields were added is shorter: those fields stay 0.
  if (fread(&h, sizeof(h), 1, f) == 1 && h.magic == kModernSlot_Magic && h.version == kModernSlot_Version &&
      h.secrets_bytes == kSecrets_FoundBytes && h.data_bytes >= offsetof(ModernSlotData, notes) &&
      h.data_bytes <= sizeof(g_modern_slot) && fread(found, sizeof(found), 1, f) == 1 &&
      fread(&g_modern_slot, h.data_bytes, 1, f) == 1) {
    memcpy(Secrets_FoundBits(), found, sizeof(found));
  } else {
    fprintf(stderr, "Ignoring %s: not a modern slot file of this version\n", path);
    ModernSlot_Clear();
  }
  fclose(f);
}

void ModernSlot_Update(void) {
  int slot = ModernSlot_Current();
  if (slot != g_modern_slot_loaded)
    ModernSlot_Load(slot);
}

void ModernSlot_Save(void) {
  int slot = ModernSlot_Current();
  if (!ModernSlot_InUse() || !g_modern_slot_files || slot < 0 || slot != g_modern_slot_loaded)
    return;
  char path[64];
  ModernSlot_Path(path, sizeof(path), slot);
  FILE *f = fopen(path, "wb");
  if (!f) {
    fprintf(stderr, "Unable to write %s\n", path);
    return;
  }
  ModernSlotHeader h = { kModernSlot_Magic, kModernSlot_Version, kSecrets_FoundBytes, sizeof(g_modern_slot) };
  fwrite(&h, sizeof(h), 1, f);
  fwrite(Secrets_FoundBits(), kSecrets_FoundBytes, 1, f);
  fwrite(&g_modern_slot, sizeof(g_modern_slot), 1, f);
  fclose(f);
}

void ModernSlot_Erase(int slot) {
  if (!g_modern_slot_files)
    return;
  char path[64];
  ModernSlot_Path(path, sizeof(path), slot);
  remove(path);
  if (slot == g_modern_slot_loaded)
    g_modern_slot_loaded = -2;  // load again (empty) when the slot is used
}

void ModernSlot_Copy(int from, int to) {
  if (!g_modern_slot_files)
    return;
  char src[64], dst[64];
  ModernSlot_Path(src, sizeof(src), from);
  ModernSlot_Path(dst, sizeof(dst), to);
  remove(dst);
  FILE *fi = fopen(src, "rb");
  if (fi) {
    FILE *fo = fopen(dst, "wb");
    uint8 buf[4096];
    size_t n;
    while (fo && (n = fread(buf, 1, sizeof(buf), fi)) > 0)
      fwrite(buf, 1, n, fo);
    if (fo)
      fclose(fo);
    fclose(fi);
  }
  if (to == g_modern_slot_loaded)
    g_modern_slot_loaded = -2;
}

static const char kMapZoom_Path[] = "saves/map-zoom.dat";
static uint8 g_map_zoom[kMapZoom_Count];

int ModernSlot_MapZoom(int map) {
  static bool loaded;
  FILE *f = !loaded && g_modern_slot_files ? fopen(kMapZoom_Path, "rb") : NULL;
  loaded = true;
  if (f) {
    if (fread(g_map_zoom, sizeof(g_map_zoom), 1, f) != 1)
      memset(g_map_zoom, 0, sizeof(g_map_zoom));
    fclose(f);
  }
  return g_map_zoom[map];
}

void ModernSlot_SetMapZoom(int map, int step) {
  if (step == ModernSlot_MapZoom(map))
    return;
  g_map_zoom[map] = step;
  FILE *f = g_modern_slot_files ? fopen(kMapZoom_Path, "wb") : NULL;
  if (f) {
    fwrite(g_map_zoom, sizeof(g_map_zoom), 1, f);
    fclose(f);
  }
}
