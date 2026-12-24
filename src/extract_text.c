// The asset extractor: the dialogue and its font.
// Ports text_compression for the US ROM: decode_strings_generic turns the ROM's text into
// strings, then compress_strings encodes them again with the greedy dictionary encoder.
// The result differs from the ROM's bytes, so both steps are needed.
#include "extract.h"
#include <stdio.h>
#include <string.h>

static const char *const kTextAlphabet[95] = {
  "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L",
  "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X",
  "Y", "Z", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j",
  "k", "l", "m", "n", "o", "p", "q", "r", "s", "t", "u", "v",
  "w", "x", "y", "z", "0", "1", "2", "3", "4", "5", "6", "7",
  "8", "9", "!", "?", "-", ".", ",", "[...]", ">", "(", ")", "[Ankh]",
  "[Waves]", "[Snake]", "[LinkL]", "[LinkR]", "\"", "[Up]", "[Down]", "[Left]", "[Right]", "'", "[1HeartL]", "[1HeartR]",
  "[2HeartL]", "[3HeartL]", "[3HeartR]", "[4HeartL]", "[4HeartR]", " ", "<", "[A]", "[B]", "[X]", "[Y]",
};

static const char *const kTextDictionary[97] = {
  "    ", "   ", "  ", "'s ", "and ", "are ", "all ", "ain", "and", "at ",
  "ast", "an", "at", "ble", "ba", "be", "bo", "can ", "che", "com",
  "ck", "des", "di", "do", "en ", "er ", "ear", "ent", "ed ", "en",
  "er", "ev", "for", "fro", "give ", "get", "go", "have", "has", "her",
  "hi", "ha", "ight ", "ing ", "in", "is", "it", "just", "know", "ly ",
  "la", "lo", "man", "ma", "me", "mu", "n't ", "non", "not", "open",
  "ound", "out ", "of", "on", "or", "per", "ple", "pow", "pro", "re ",
  "re", "some", "se", "sh", "so", "st", "ter ", "thin", "ter", "tha",
  "the", "thi", "to", "tr", "up", "ver", "with", "wa", "we", "wh",
  "wi", "you", "Her", "Tha", "The", "Thi", "You",
};

static const char *const kTextCommandNames[24] = {
  "NextPic", "Choose", "Item", "Name", "Window", "Number", "Position", "ScrollSpd",
  "Selchg", "Unused_Crash", "Choose3", "Choose2", "Scroll", "1", "2", "3",
  "Color", "Wait", "Sound", "Speed", "Unused_Mark", "Unused_Mark2", "Unused_Clear", "Waitkey",
};

static const uint8 kTextCommandLengths[25] = {
  1, 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1, 1,
};

enum {
  kCommandStart = 0x67,
  kEndMessage = 0x7f,
  kSwitchBank = 0x80,
  kDictBase = 0x88,
  kFinish = 0xff,
  kMaxStrings = 512,
};

static void AppendStr(ByteArray *s, const char *t) {
  Bytes_Append(s, t, strlen(t));
}

// decode_strings_generic for the US ROM. Each string is NUL-terminated in out.
static int DecodeStrings(ByteArray *out) {
  static const uint32 kRomAddrs[2] = { 0x9c8000, 0x8edf40 };
  uint32 p = kRomAddrs[0];
  int rom_idx = 1, count = 0;
  for (;;) {
    ByteArray s = { 0 };
    for (;;) {
      uint8 c = Rom_Byte(p);
      int len = (c >= kCommandStart && c < kSwitchBank) ? kTextCommandLengths[c - kCommandStart] : 1;
      p += len;
      if (c == kEndMessage)
        break;
      if (c < kCommandStart) {
        if (c >= countof(kTextAlphabet))
          return -1;
        AppendStr(&s, kTextAlphabet[c]);
      } else if (c < kSwitchBank) {
        char buf[48];
        if (len == 2)
          snprintf(buf, sizeof(buf), "[%s %.2d]", kTextCommandNames[c - kCommandStart], Rom_Byte(p - 1));
        else
          snprintf(buf, sizeof(buf), "[%s]", kTextCommandNames[c - kCommandStart]);
        AppendStr(&s, buf);
      } else if (c == kFinish) {
        Bytes_Free(&s);
        return count;
      } else if (c == kSwitchBank) {
        if (rom_idx >= 2)
          return -1;
        p = kRomAddrs[rom_idx++];
        s.size = 0;  // the text before the switch is not kept
      } else if (c < kDictBase) {
        return -1;
      } else {
        if (c - kDictBase >= countof(kTextDictionary))
          return -1;
        AppendStr(&s, kTextDictionary[c - kDictBase]);
      }
    }
    if (count >= kMaxStrings)
      return -1;
    Bytes_Append(out, s.data, s.size);
    ByteArray_AppendByte(out, 0);
    Bytes_Free(&s);
    count++;
  }
}

// compress_strings: at each place, the first dictionary entry (in dictionary order)
// that starts with the same character and matches; else a bracketed alphabet entry or
// command; else one character.
static bool CompressString(const char *s, ByteArray *r) {
  size_t i = 0, n = strlen(s);
  while (i < n) {
    const char *a = s + i;
    bool done = false;
    for (size_t k = 0; k < countof(kTextDictionary) && !done; k++) {
      const char *d = kTextDictionary[k];
      if (d[0] == a[0] && strncmp(a, d, strlen(d)) == 0) {
        ByteArray_AppendByte(r, (uint8)(kDictBase + k));
        i += strlen(d);
        done = true;
      }
    }
    if (done)
      continue;
    if (a[0] == '[') {
      const char *end = strchr(a, ']');
      if (!end)
        return false;
      size_t toklen = end - a + 1;
      for (size_t k = 0; k < countof(kTextAlphabet) && !done; k++) {
        if (strlen(kTextAlphabet[k]) == toklen && strncmp(a, kTextAlphabet[k], toklen) == 0) {
          ByteArray_AppendByte(r, (uint8)k);
          done = true;
        }
      }
      if (!done) {
        char cmd[48];
        size_t cmdlen = toklen - 2;
        if (cmdlen >= sizeof(cmd))
          return false;
        memcpy(cmd, a + 1, cmdlen);
        cmd[cmdlen] = 0;
        char *space = strchr(cmd, ' ');
        int param = -1;
        if (space) {
          *space = 0;
          param = atoi(space + 1);
        }
        size_t k = 0;
        while (k < countof(kTextCommandNames) && strcmp(kTextCommandNames[k], cmd) != 0)
          k++;
        if (k == countof(kTextCommandNames) || kTextCommandLengths[k] != (param < 0 ? 1 : 2))
          return false;
        ByteArray_AppendByte(r, (uint8)(k + kCommandStart));
        if (param >= 0)
          ByteArray_AppendByte(r, (uint8)param);
      }
      i += toklen;
      continue;
    }
    size_t k = 0;
    while (k < countof(kTextAlphabet) && !(kTextAlphabet[k][0] == a[0] && kTextAlphabet[k][1] == 0))
      k++;
    if (k == countof(kTextAlphabet))
      return false;
    ByteArray_AppendByte(r, (uint8)k);
    i++;
  }
  return true;
}

void Extract_Dialogue(void) {
  ByteArray text = { 0 };
  int count = DecodeStrings(&text);
  // A ROM with 396 strings lacks one; the Python tool inserts it as string 5.
  static const char kExtra[] = "[Speed 00]0- [Number 00]. 1- [Number 01][2]2- [Number 02]. 3- [Number 03]";
  const char *strs[kMaxStrings + 1];
  int n = 0;
  for (size_t p = 0; count > 0 && p < text.size; p += strlen((char *)text.data + p) + 1) {
    if (count == 396 && n == 4)
      strs[n++] = kExtra;
    strs[n++] = (const char *)text.data + p;
  }

  ByteArray *parts = calloc(n + 1, sizeof(ByteArray));
  ByteArray dict_parts[countof(kTextDictionary)] = { { 0 } };
  ByteArray lang[2] = { { 0 } }, all_langs = { 0 };
  bool ok = count > 0 && parts;
  for (int i = 0; ok && i < n; i++)
    ok = CompressString(strs[i], &parts[i]);
  if (!ok) {
    Asset_AddBytes("kDialogue", NULL, 0);  // the name check fails the extraction
    goto done;
  }
  // encode_dictionary: each character of each entry as its alphabet index.
  for (size_t k = 0; k < countof(kTextDictionary); k++) {
    for (const char *c = kTextDictionary[k]; *c; c++) {
      size_t j = 0;
      while (j < countof(kTextAlphabet) - 1 && !(kTextAlphabet[j][0] == *c && kTextAlphabet[j][1] == 0))
        j++;
      ByteArray_AppendByte(&dict_parts[k], (uint8)j);
    }
  }
  PackArrays(&lang[0], dict_parts, countof(kTextDictionary));
  PackArrays(&lang[1], parts, n);
  PackArrays(&all_langs, lang, 2);
  Asset_AddPacked("kDialogue", &all_langs, 1);
done:
  for (size_t k = 0; k < countof(kTextDictionary); k++)
    Bytes_Free(&dict_parts[k]);
  for (int i = 0; parts && i < n; i++)
    Bytes_Free(&parts[i]);
  free(parts);
  Bytes_Free(&lang[0]);
  Bytes_Free(&lang[1]);
  Bytes_Free(&all_langs);
  Bytes_Free(&text);

  // The font round trips through font.png to the ROM's bytes: 256 2bpp characters and
  // the widths of the first 99.
  ByteArray font[2] = { { 0 } }, fonts = { 0 };
  Bytes_Append(&font[0], Rom_Ptr(0x8e8000, 256 * 16), 256 * 16);
  Bytes_Append(&font[1], Rom_Ptr(0x8ecadf, 99), 99);
  PackArrays(&fonts, font, 2);
  Asset_AddPacked("kDialogueFont", &fonts, 1);
  Bytes_Free(&font[0]);
  Bytes_Free(&font[1]);
  Bytes_Free(&fonts);

  // One language, "us", at index 0 with flags 0.
  ByteArray map[2] = { { 0 } }, maps = { 0 };
  Bytes_Append(&map[0], "us", 2);
  Bytes_Append(&map[1], "\0\0\0", 3);
  PackArrays(&maps, map, 2);
  Asset_AddPacked("kDialogueMap", &maps, 1);
  Bytes_Free(&map[0]);
  Bytes_Free(&map[1]);
  Bytes_Free(&maps);
}
