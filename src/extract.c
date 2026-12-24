// The asset extractor: the core, the asset file, and the assets that are plain ROM data.
// See extract.h. The Python tool in assets/ stays the reference: after a change there,
// rebuild both and compare the files byte for byte.
#include "extract.h"
#include "assets.h"
#include <stdio.h>
#include <string.h>

// The SHA-256 of the US ROM (the SHA-1 is 6D4F10A8B10E10DBE624CB23CF03B88BB8252973).
static const uint8 kUsRomSha256[32] = {
  0x66, 0x87, 0x1d, 0x66, 0xbe, 0x19, 0xad, 0x2c, 0x34, 0xc9, 0x27, 0xd6, 0xb1, 0x4c, 0xd8, 0xeb,
  0x6f, 0xc3, 0x18, 0x19, 0x65, 0xb6, 0xe5, 0x17, 0xcb, 0x36, 0x1f, 0x73, 0x16, 0x00, 0x9c, 0xfb,
};

static const uint8 *g_rom;
static size_t g_rom_size;
static const char *g_extract_error;

typedef struct Asset {
  const char *name;
  ByteArray data;
} Asset;
static Asset g_assets[kNumberOfAssets];
static int g_num_assets;

static void Extract_Fail(const char *msg) {
  if (!g_extract_error)
    g_extract_error = msg;
}

// ---- SHA-256 (FIPS 180-4) ----

typedef struct Sha256 {
  uint32 h[8];
  uint8 block[64];
  uint64 length;
  size_t used;
} Sha256;

static const uint32 kSha256K[64] = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static uint32 Ror32(uint32 x, int n) {
  return x >> n | x << (32 - n);
}

static void Sha256_Block(Sha256 *s) {
  uint32 w[64];
  for (int i = 0; i < 16; i++)
    w[i] = (uint32)s->block[i * 4] << 24 | s->block[i * 4 + 1] << 16 | s->block[i * 4 + 2] << 8 | s->block[i * 4 + 3];
  for (int i = 16; i < 64; i++) {
    uint32 s0 = Ror32(w[i - 15], 7) ^ Ror32(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32 s1 = Ror32(w[i - 2], 17) ^ Ror32(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32 a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
  uint32 e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
  for (int i = 0; i < 64; i++) {
    uint32 t1 = h + (Ror32(e, 6) ^ Ror32(e, 11) ^ Ror32(e, 25)) + ((e & f) ^ (~e & g)) + kSha256K[i] + w[i];
    uint32 t2 = (Ror32(a, 2) ^ Ror32(a, 13) ^ Ror32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
  }
  s->h[0] += a, s->h[1] += b, s->h[2] += c, s->h[3] += d;
  s->h[4] += e, s->h[5] += f, s->h[6] += g, s->h[7] += h;
}

static void Sha256_Init(Sha256 *s) {
  static const uint32 kInit[8] = {
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
  };
  memcpy(s->h, kInit, sizeof(kInit));
  s->length = 0;
  s->used = 0;
}

static void Sha256_Update(Sha256 *s, const uint8 *data, size_t size) {
  s->length += size;
  while (size--) {
    s->block[s->used++] = *data++;
    if (s->used == 64) {
      Sha256_Block(s);
      s->used = 0;
    }
  }
}

static void Sha256_Final(Sha256 *s, uint8 out[32]) {
  uint64 bits = s->length * 8;
  uint8 pad = 0x80;
  Sha256_Update(s, &pad, 1);
  pad = 0;
  while (s->used != 56)
    Sha256_Update(s, &pad, 1);
  for (int i = 0; i < 8; i++) {
    s->block[56 + i] = (uint8)(bits >> (56 - i * 8));
  }
  Sha256_Block(s);
  for (int i = 0; i < 32; i++)
    out[i] = (uint8)(s->h[i >> 2] >> (24 - (i & 3) * 8));
}

// ---- Byte arrays ----

void Bytes_Append(ByteArray *a, const void *data, size_t size) {
  if (size)
    ByteArray_AppendData(a, data, size);
}

void Bytes_Free(ByteArray *a) {
  ByteArray_Destroy(a);
  memset(a, 0, sizeof(*a));
}

// ---- ROM reads ----

static size_t Rom_Offset(uint32 ea) {
  if (!(ea & 0x8000)) {
    Extract_Fail("Bad ROM address");
    return 0;
  }
  return ((ea >> 16) & 0x7f) * 0x8000 + (ea & 0x7fff);
}

const uint8 *Rom_Ptr(uint32 ea, size_t n) {
  static const uint8 kZeros[0x8000];
  size_t offs = Rom_Offset(ea);
  if (offs + n > g_rom_size || n > sizeof(kZeros) * 8) {
    Extract_Fail("ROM read out of range");
    return n <= sizeof(kZeros) ? kZeros : NULL;
  }
  return g_rom + offs;
}

uint8 Rom_Byte(uint32 ea) {
  return *Rom_Ptr(ea, 1);
}

uint16 Rom_Word(uint32 ea) {
  return Rom_Byte(ea) | Rom_Byte(ea + 1) << 8;
}

uint32 Rom_Long(uint32 ea) {
  return Rom_Word(ea) | Rom_Byte(ea + 2) << 16;
}

size_t Rom_Decompress(uint32 start, bool offset_is_be, ByteArray *out) {
  ByteArray tmp = { 0 };
  ByteArray *r = out ? out : &tmp;
  size_t base = r->size;
  uint32 ea = start;
#define NEXT() (v = Rom_Byte(ea), ea++, (ea & 0xffff) == 0 ? ea += 0x8000 : 0, v)
  uint8 v;
  while (!g_extract_error) {
    uint8 b = NEXT();
    if (b == 0xff)
      break;
    int cmd, len;
    if ((b & 0xe0) != 0xe0) {
      len = b & 0x1f;
      cmd = b & 0xe0;
    } else {
      cmd = (b << 3) & 0xe0;
      len = (b & 3) << 8;
      len |= NEXT();
    }
    len++;
    if (cmd == 0x00) {  // literal
      while (len--)
        ByteArray_AppendByte(r, NEXT());
    } else if (cmd & 0x80) {  // copy from earlier output
      uint32 offs = NEXT() << 8;
      offs |= NEXT();
      if (!offset_is_be)
        offs = ((offs >> 8) | (offs << 8)) & 0xffff;
      while (len--) {
        if (base + offs >= r->size) {
          Extract_Fail("Bad compressed data");
          break;
        }
        ByteArray_AppendByte(r, r->data[base + offs++]);
      }
    } else if (!(cmd & 0x40)) {  // fill
      uint8 c = NEXT();
      while (len--)
        ByteArray_AppendByte(r, c);
    } else if (!(cmd & 0x20)) {  // fill with a word
      uint8 c1 = NEXT(), c2 = NEXT();
      while (len) {
        ByteArray_AppendByte(r, c1);
        if (len == 1)
          break;
        ByteArray_AppendByte(r, c2);
        len -= 2;
      }
    } else {  // increasing bytes
      uint8 c = NEXT();
      while (len--)
        ByteArray_AppendByte(r, c++);
    }
  }
#undef NEXT
  Bytes_Free(&tmp);
  return (ea - start) & 0x7fff;
}

// ---- Assets ----

static ByteArray *Asset_New(const char *name) {
  if (g_num_assets >= kNumberOfAssets) {
    Extract_Fail("Too many assets");
    static ByteArray dummy;
    dummy.size = 0;
    return &dummy;
  }
  Asset *a = &g_assets[g_num_assets++];
  a->name = name;
  return &a->data;
}

void Asset_AddBytes(const char *name, const void *data, size_t size) {
  Bytes_Append(Asset_New(name), data, size);
}

void Asset_AddWords(const char *name, const uint16 *data, size_t count) {
  ByteArray *a = Asset_New(name);
  for (size_t i = 0; i < count; i++) {
    ByteArray_AppendByte(a, data[i] & 0xff);
    ByteArray_AppendByte(a, data[i] >> 8);
  }
}

void Asset_AddRomBytes(const char *name, uint32 ea, size_t n) {
  Asset_AddBytes(name, Rom_Ptr(ea, n), n);
}

void Asset_AddRomWords(const char *name, uint32 ea, size_t count) {
  Asset_AddRomBytes(name, ea, count * 2);
}

static void AppendU16(ByteArray *a, uint32 v) {
  ByteArray_AppendByte(a, v & 0xff);
  ByteArray_AppendByte(a, (v >> 8) & 0xff);
}

static void AppendU32(ByteArray *a, uint32 v) {
  AppendU16(a, v & 0xffff);
  AppendU16(a, v >> 16);
}

void PackArrays(ByteArray *out, const ByteArray *parts, int count) {
  if (count == 0)
    return;
  uint32 offs = 0;
  for (int i = 0; i < count - 1; i++)
    offs += (uint32)parts[i].size;
  bool small = offs < 65536 && count <= 8192;
  offs = 0;
  for (int i = 0; i < count - 1; i++) {
    offs += (uint32)parts[i].size;
    if (small)
      AppendU16(out, offs);
    else
      AppendU32(out, offs);
  }
  for (int i = 0; i < count; i++)
    Bytes_Append(out, parts[i].data, parts[i].size);
  AppendU16(out, (small ? 0 : 8192) + count - 1);
}

void Asset_AddPacked(const char *name, const ByteArray *parts, int count) {
  PackArrays(Asset_New(name), parts, count);
}

// ---- The assets that are ROM data ----

// compile_music rebuilds each song bank from the decoded songs, and checks that every
// byte it writes equals the bank as the game loads it. So a sound bank asset is the
// loaded bank, cut to the address ranges the compiler writes.
static void Extract_SoundBanks(void) {
  static const struct {
    const char *name;
    uint32 rom_addr;
    uint16 ranges[8][2];
  } kBanks[] = {
    { "kSoundBank_intro", 0x998000, {
      { 0x17c0, 4240 }, { 0x2880, 523 }, { 0x2b00, 1672 }, { 0x3c00, 112 },
      { 0x3d00, 174 }, { 0x3e00, 225 }, { 0x4000, 31392 }, { 0xd000, 11694 } } },
    { "kSoundBank_indoor", 0x9b8000, { { 0x2b00, 1292 }, { 0xd000, 11454 } } },
    { "kSoundBank_ending", 0x9ad380, { { 0x2900, 4152 }, { 0xd000, 4192 } } },
  };
  uint8 *memory = calloc(65536, 1);
  if (!memory) {
    Extract_Fail("Out of memory");
    return;
  }
  for (size_t b = 0; b < countof(kBanks); b++) {
    // decode_music.load_sound_bank: blocks of (length, target address, data).
    memset(memory, 0, 65536);
    uint32 ea = kBanks[b].rom_addr;
    for (int j = 0; j <= 256 && !g_extract_error; j++) {
      uint32 numbytes = Rom_Word(ea), target = Rom_Word(ea + 2);
      if (numbytes == 0)
        break;
      ea += 4;
      for (uint32 i = 0; i < numbytes && target + i < 65536; i++) {
        memory[target + i] = Rom_Byte(ea);
        ea += 1;
        if ((ea & 0xffff) < 0x8000)
          ea += 0x8000;
      }
    }
    // compile_music.produce_loadable_seq: the same block format, ending with a zero length.
    ByteArray *a = Asset_New(kBanks[b].name);
    for (int i = 0; i < 8 && kBanks[b].ranges[i][1]; i++) {
      uint32 start = kBanks[b].ranges[i][0], len = kBanks[b].ranges[i][1];
      AppendU16(a, len);
      AppendU16(a, start);
      Bytes_Append(a, memory + start, len);
    }
    AppendU16(a, 0);
  }
  free(memory);
}

// The compressed graphics sheets, copied as they are.
static const uint32 kCompSpritePtrs[108] = {
  0x10f000, 0x10f600, 0x10fc00, 0x118200, 0x118800, 0x118e00, 0x119400, 0x119a00,
  0x11a000, 0x11a600, 0x11ac00, 0x11b200, 0x14fffc, 0x1585d4, 0x158ab6, 0x158fbe,
  0x1593f8, 0x1599a6, 0x159f32, 0x15a3d7, 0x15a8f1, 0x15aec6, 0x15b418, 0x15b947,
  0x15bed0, 0x15c449, 0x15c975, 0x15ce7c, 0x15d394, 0x15d8ac, 0x15ddc0, 0x15e34c,
  0x15e8e8, 0x15ee31, 0x15f3a6, 0x15f92d, 0x15feba, 0x1682ff, 0x1688e0, 0x168e41,
  0x1692df, 0x169883, 0x169cd0, 0x16a26e, 0x16a275, 0x16a787, 0x16aa06, 0x16ae9d,
  0x16b3ff, 0x16b87e, 0x16be6b, 0x16c13d, 0x16c619, 0x16cbbb, 0x16d0f1, 0x16d641,
  0x16d95a, 0x16dd99, 0x16e278, 0x16e760, 0x16ed25, 0x16f20f, 0x16f6b7, 0x16fa5f,
  0x16fd29, 0x1781cd, 0x17868d, 0x178b62, 0x178fd5, 0x179527, 0x17994b, 0x179ea7,
  0x17a30e, 0x17a805, 0x17acf8, 0x17b2a2, 0x17b7f9, 0x17bc93, 0x17c237, 0x17c78e,
  0x17cd55, 0x17d2bc, 0x17d82f, 0x17dcec, 0x17e1cc, 0x17e36b, 0x17e842, 0x17eb38,
  0x17ed58, 0x17f06c, 0x17f4fd, 0x17fa39, 0x17ff86, 0x18845c, 0x1889a1, 0x188d64,
  0x18919d, 0x189610, 0x189857, 0x189b24, 0x189dd2, 0x18a03f, 0x18a4ed, 0x18a7ba,
  0x18aedf, 0x18af0d, 0x18b520, 0x18b953,
};

static const uint32 kCompBgPtrs[115] = {
  0x11b800, 0x11bce2, 0x11c15f, 0x11c675, 0x11cb84, 0x11cf4c, 0x11d2ce, 0x11d726,
  0x11d9cf, 0x11dec4, 0x11e393, 0x11e893, 0x11ed7d, 0x11f283, 0x11f746, 0x11fc21,
  0x11fff2, 0x128498, 0x128a0e, 0x128f30, 0x129326, 0x129804, 0x129d5b, 0x12a272,
  0x12a6fe, 0x12aa77, 0x12ad83, 0x12b167, 0x12b51d, 0x12b840, 0x12bd54, 0x12c1c9,
  0x12c73d, 0x12cc86, 0x12d198, 0x12d6b1, 0x12db6a, 0x12e0ea, 0x12e6bd, 0x12eb51,
  0x12f135, 0x12f6c5, 0x12fc71, 0x138129, 0x138693, 0x138bad, 0x139117, 0x139609,
  0x139b21, 0x13a074, 0x13a619, 0x13ab2b, 0x13b00c, 0x13b4f5, 0x13b9eb, 0x13bebf,
  0x13c3ce, 0x13c817, 0x13cb68, 0x13cfb5, 0x13d460, 0x13d8c2, 0x13dd7a, 0x13e266,
  0x13e7af, 0x13ece5, 0x13f245, 0x13f6f0, 0x13fc30, 0x1480e9, 0x14863b, 0x148a7c,
  0x148f2a, 0x149346, 0x1497ed, 0x149cc2, 0x14a173, 0x14a61d, 0x14ab5d, 0x14b083,
  0x14b4bd, 0x14b94e, 0x14be0e, 0x14c291, 0x14c7ba, 0x14cce4, 0x14d1db, 0x14d6bd,
  0x14db77, 0x14ded1, 0x14e2ac, 0x14e754, 0x14ebae, 0x14ef4e, 0x14f309, 0x14f6f4,
  0x14fa55, 0x14ff8c, 0x14ff93, 0x14ff9a, 0x14ffa1, 0x14ffa8, 0x14ffaf, 0x14ffb6,
  0x14ffbd, 0x14ffc4, 0x14ffcb, 0x14ffd2, 0x14ffd9, 0x14ffe0, 0x14ffe7, 0x14ffee,
  0x14fff5, 0x18b520, 0x18b953,
};

// A packed asset of compressed blocks, each copied with its compressed length.
static void AddCompressedBlocks(const char *name, const uint32 *ptrs, int count,
                                int raw_count, size_t raw_size, bool offset_is_be) {
  ByteArray parts[160] = { 0 };
  for (int i = 0; i < count && i < (int)countof(parts); i++) {
    size_t n = i < raw_count ? raw_size : Rom_Decompress(ptrs[i], offset_is_be, NULL);
    Bytes_Append(&parts[i], Rom_Ptr(ptrs[i], n), n);
  }
  Asset_AddPacked(name, parts, count);
  for (int i = 0; i < count && i < (int)countof(parts); i++)
    Bytes_Free(&parts[i]);
}

static void Extract_Images(void) {
  AddCompressedBlocks("kSprGfx", kCompSpritePtrs, 108, 12, 0x600, false);
  AddCompressedBlocks("kBgGfx", kCompBgPtrs, 115, 0, 0, false);
}

static void Extract_Misc(void) {
  Asset_AddRomBytes("kOverworldMapGfx", 0x18c000, 0x4000);
  Asset_AddRomBytes("kLightOverworldTilemap", 0xac727, 4096);
  Asset_AddRomBytes("kDarkOverworldTilemap", 0xad727, 1024);
  Asset_AddRomWords("kPredefinedTileData", 0x9b52, 6438);
  Asset_AddRomWords("kMap16ToMap8", 0x8f8000, 3752 * 4);
  Asset_AddRomBytes("kGeneratedWishPondItem", 0x888450, 256);
  Asset_AddRomBytes("kGeneratedBombosArr", 0x8890fc, 256);
  Asset_AddRomBytes("kGeneratedEndSequence15", 0x8ead25, 256);
  Asset_AddRomBytes("kEnding_Credits_Text", 0x8eb178, 1989);
  Asset_AddRomWords("kEnding_Credits_Offs", 0x8eb93d, 394);
  Asset_AddRomWords("kEnding_MapData", 0x8eb038, 160);
  Asset_AddRomWords("kEnding0_Offs", 0x8ec2e1, 17);
  Asset_AddRomBytes("kEnding0_Data", 0x8ebf4c, 917);
  Asset_AddRomWords("kPalette_DungBgMain", 0x9bd734, 1800);
  Asset_AddRomWords("kPalette_MainSpr", 0x9bd218, 120);
  Asset_AddRomWords("kPalette_ArmorAndGloves", 0x9bd308, 75);
  Asset_AddRomWords("kPalette_Sword", 0x9bd630, 12);
  Asset_AddRomWords("kPalette_Shield", 0x9bd648, 12);
  Asset_AddRomWords("kPalette_SpriteAux3", 0x9bd39e, 84);
  Asset_AddRomWords("kPalette_MiscSprite_Indoors", 0x9bd446, 77);
  Asset_AddRomWords("kPalette_SpriteAux1", 0x9bd4e0, 168);
  Asset_AddRomWords("kPalette_OverworldBgMain", 0x9be6c8, 210);
  Asset_AddRomWords("kPalette_OverworldBgAux12", 0x9be86c, 420);
  Asset_AddRomWords("kPalette_OverworldBgAux3", 0x9be604, 98);
  Asset_AddRomWords("kPalette_PalaceMapBg", 0x9be544, 96);
  Asset_AddRomWords("kPalette_PalaceMapSpr", 0x9bd70a, 21);
  Asset_AddRomWords("kHudPalData", 0x9bd660, 64);
  Asset_AddRomWords("kOverworldMapPaletteData", 0x8adb27, 256);
}

static void Extract_DungeonMap(void) {
  static const uint8 kSizes[14] = { 75, 125, 50, 75, 175, 75, 50, 75, 50, 200, 150, 75, 100, 200 };
  ByteArray layout[14] = { 0 }, tiles[14] = { 0 };
  for (int i = 0; i < 14; i++) {
    const uint8 *b = Rom_Ptr(0xa0000 + Rom_Word(0x8af605 + i * 2), kSizes[i]);
    Bytes_Append(&layout[i], b, kSizes[i]);
    int used = 0;  // the floor layout's tiles that are not 0x0f
    for (int j = 0; j < kSizes[i]; j++)
      used += (b[j] != 0xf);
    Bytes_Append(&tiles[i], Rom_Ptr(0xa0000 + Rom_Word(0x8afbe4 + i * 2), used), used);
  }
  Asset_AddPacked("kDungMap_FloorLayout", layout, 14);
  Asset_AddPacked("kDungMap_Tiles", tiles, 14);
  for (int i = 0; i < 14; i++) {
    Bytes_Free(&layout[i]);
    Bytes_Free(&tiles[i]);
  }
}

static void Extract_Tilemaps(void) {
  static const uint32 kSrcs[6] = { 0xcdd6d, 0xce7bf, 0xce2a8, 0xce63c, 0xce456, 0xeda9c };
  for (int i = 0; i < 6; i++) {
    // Blocks of a 4-byte header and data (2 bytes when it fills), up to a byte with bit 7.
    uint32 p = kSrcs[i];
    while (!(Rom_Byte(p) & 0x80) && !g_extract_error) {
      bool fill = Rom_Byte(p + 2) & 0x40;
      uint32 len = ((Rom_Byte(p + 2) << 8 | Rom_Byte(p + 3)) & 0x3fff) + 1;
      p += 4 + (fill ? 2 : len);
    }
    static char name[6][16];
    snprintf(name[i], sizeof(name[i]), "kBgTilemap_%d", i);
    Asset_AddRomBytes(name[i], kSrcs[i], p - kSrcs[i] + 1);
  }
}

static void Extract_OverworldMaps(void) {
  uint32 ptrs[160];
  for (int i = 0; i < 160; i++)
    ptrs[i] = Rom_Long(0x82f94d + i * 3);
  AddCompressedBlocks("kOverworld_Hibytes_Comp", ptrs, 160, 0, 0, true);
  for (int i = 0; i < 160; i++)
    ptrs[i] = Rom_Long(0x82fb2d + i * 3);
  AddCompressedBlocks("kOverworld_Lobytes_Comp", ptrs, 160, 0, 0, true);
}

static void Extract_All(void) {
  Extract_SoundBanks();
  Extract_DungeonRooms();
  ByteArray damage = { 0 };
  Rom_Decompress(0x83e800, true, &damage);
  Asset_AddBytes("kEnemyDamageData", damage.data, damage.size);
  Bytes_Free(&damage);
  Asset_AddRomBytes("kLinkGraphics", 0x108000, 0x7000);
  Extract_DungeonSprites();
  // The 32x32 to 16x16 tile tables. Their text form packs back to the same bytes.
  Asset_AddRomBytes("kMap32ToMap16_0", 0x838000, 2218 * 6);
  Asset_AddRomBytes("kMap32ToMap16_1", 0x83b400, 2218 * 6);
  Asset_AddRomBytes("kMap32ToMap16_2", 0x848000, 2218 * 6);
  Asset_AddRomBytes("kMap32ToMap16_3", 0x84b400, 2218 * 6);
  Extract_Images();
  Extract_Misc();
  Extract_Dialogue();
  Extract_DungeonMap();
  Extract_Tilemaps();
  Extract_OverworldMaps();
  Extract_OverworldTables();
}

// write_assets_to_file: the signature, sizes, names, then each asset 4-byte aligned.
static bool WriteAssets(FILE *f) {
  static const uint8 kSig[48] = { kAssets_Sig };
  ByteArray names = { 0 }, out = { 0 };
  for (int i = 0; i < g_num_assets; i++)
    Bytes_Append(&names, g_assets[i].name, strlen(g_assets[i].name) + 1);
  // The signature holds a hash of the names, so this checks the names and their order.
  Sha256 s;
  uint8 hash[32];
  Sha256_Init(&s);
  Sha256_Update(&s, names.data, names.size);
  Sha256_Final(&s, hash);
  if (g_num_assets != kNumberOfAssets || memcmp(hash, kSig + 16, 32) != 0) {
    Bytes_Free(&names);
    Extract_Fail("The extracted asset names do not match src/assets.h");
    return false;
  }
  Bytes_Append(&out, kSig, 48);
  for (int i = 0; i < 32; i++)
    ByteArray_AppendByte(&out, 0);
  AppendU32(&out, g_num_assets);
  AppendU32(&out, (uint32)names.size);
  for (int i = 0; i < g_num_assets; i++)
    AppendU32(&out, (uint32)g_assets[i].data.size);
  Bytes_Append(&out, names.data, names.size);
  for (int i = 0; i < g_num_assets; i++) {
    while (out.size & 3)
      ByteArray_AppendByte(&out, 0);
    Bytes_Append(&out, g_assets[i].data.data, g_assets[i].data.size);
  }
  bool ok = !g_extract_error && fwrite(out.data, 1, out.size, f) == out.size;
  Bytes_Free(&names);
  Bytes_Free(&out);
  return ok;
}

const char *ExtractAssets(const char *rom_path, const char *out_path) {
  g_extract_error = NULL;
  FILE *f = fopen(rom_path, "rb");
  if (!f)
    return "Unable to open the ROM";
  ByteArray rom = { 0 };
  uint8 buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && rom.size < 0x400000)
    Bytes_Append(&rom, buf, n);
  fclose(f);
  // Skip a copier header, as util.LoadedRom does.
  size_t skip = (rom.size & 0xfffff) == 0x200 ? 0x200 : 0;
  g_rom = rom.data + skip;
  g_rom_size = rom.size - skip;

  Sha256 s;
  uint8 hash[32];
  Sha256_Init(&s);
  Sha256_Update(&s, g_rom, g_rom_size);
  Sha256_Final(&s, hash);
  if (memcmp(hash, kUsRomSha256, 32) != 0) {
    Bytes_Free(&rom);
    return "This is not the US ROM of A Link to the Past (SHA-1 6D4F10A8B10E10DBE624CB23CF03B88BB8252973)";
  }

  g_num_assets = 0;
  Extract_All();
  const char *err = g_extract_error;
  if (!err) {
    f = fopen(out_path, "wb");
    if (!f) {
      err = "Unable to write the assets file";
    } else {
      bool ok = WriteAssets(f);
      if (fclose(f) != 0 || !ok)
        err = g_extract_error ? g_extract_error : "Unable to write the assets file";
      if (err)
        remove(out_path);
    }
  }
  for (int i = 0; i < g_num_assets; i++)
    Bytes_Free(&g_assets[i].data);
  g_num_assets = 0;
  Bytes_Free(&rom);
  g_rom = NULL;
  g_rom_size = 0;
  return err;
}
