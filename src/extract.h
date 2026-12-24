// The asset extractor: builds zelda3_assets.dat from the US ROM, with no Python.
// It makes the same file, byte for byte, as `assets/restool.py --extract-from-rom`.
// The Python tool extracts the ROM to text and images, then compiles them back.
// For the one supported ROM most of those round trips give back the ROM's own bytes,
// so this code copies those tables and rebuilds only what the round trip changes.
#pragma once
#include "types.h"
#include "util.h"

// Reads the ROM at rom_path and writes the assets file to out_path.
// Returns NULL on success, or an error message.
const char *ExtractAssets(const char *rom_path, const char *out_path);

// ---- Shared by the extract_*.c files ----

// ByteArray and ByteArray_AppendByte come from util.h.
void Bytes_Append(ByteArray *a, const void *data, size_t size);
void Bytes_Free(ByteArray *a);  // frees and empties, so the array can be used again

// ROM reads use SNES LoROM addresses (0x9c8000); bit 23 is ignored.
uint8 Rom_Byte(uint32 ea);
uint16 Rom_Word(uint32 ea);
uint32 Rom_Long(uint32 ea);
// n bytes from ea, across bank ends (LoROM banks follow each other in the file).
const uint8 *Rom_Ptr(uint32 ea, size_t n);
// The game's decompressor. Appends the output to out (if not NULL) and returns the
// compressed length, as util.decomp does.
size_t Rom_Decompress(uint32 ea, bool offset_is_be, ByteArray *out);

// Assets are added in the order of compile_resources.print_all.
void Asset_AddBytes(const char *name, const void *data, size_t size);
void Asset_AddWords(const char *name, const uint16 *data, size_t count);
void Asset_AddRomBytes(const char *name, uint32 ea, size_t n);
void Asset_AddRomWords(const char *name, uint32 ea, size_t count);
// pack_arrays: the parts, then their end offsets.
void Asset_AddPacked(const char *name, const ByteArray *parts, int count);
void PackArrays(ByteArray *out, const ByteArray *parts, int count);

void Extract_DungeonRooms(void);
void Extract_DungeonSprites(void);
void Extract_OverworldTables(void);
void Extract_Dialogue(void);
