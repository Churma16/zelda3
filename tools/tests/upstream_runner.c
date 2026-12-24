// Plays a script on the upstream game (snesrev/zelda3) with no window, and saves pictures.
// It is the part of tools/headless.c that upstream's code can build, so the same script gives
// the pictures that classic.sh compares ours with. upstream.sh builds and runs it.
//
//   upstream_runner <game folder> <ini> <reference save> <script> <FRAME:file.bmp>...
#include "main_copy.inc"
#include <unistd.h>

static const char *const kButtons[12] = { "B", "Y", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "A", "X", "L", "R" };

// The next "count:BUTTON+BUTTON" step of the script. Returns the text after it.
static const char *NextStep(const char *s, int *count, int *buttons) {
  *count = strtol(s, (char **)&s, 10);
  *buttons = 0;
  if (*s == ':')
    s++;
  while (*s && *s != ',') {
    size_t n = strcspn(s, "+,");
    for (int i = 0; i < 12; i++)
      if (strlen(kButtons[i]) == n && strncmp(kButtons[i], s, n) == 0)
        *buttons |= 1 << i;
    s += n + (s[n] == '+');
  }
  return s + (*s == ',');
}

// The same file as WriteBmp in tools/headless.c makes.
static void WriteBmp(const char *path, const uint8 *pixels, int w, int h) {
  FILE *f = fopen(path, "wb");
  if (!f)
    Die("Cannot write a picture");
  uint8 hdr[54] = { 'B', 'M' };
  *(uint32 *)(hdr + 2) = 54 + w * h * 4;
  *(uint32 *)(hdr + 10) = 54;
  *(uint32 *)(hdr + 14) = 40;
  *(int32 *)(hdr + 18) = w;
  *(int32 *)(hdr + 22) = -h;  // top-down
  *(uint16 *)(hdr + 26) = 1;
  *(uint16 *)(hdr + 28) = 32;
  fwrite(hdr, 1, 54, f);
  fwrite(pixels, 4, w * h, f);
  fclose(f);
}

int main(int argc, char **argv) {
  if (argc < 5 || chdir(argv[1]) != 0) {
    fprintf(stderr, "Usage: upstream_runner <game folder> <ini> <reference save> <script> <FRAME:file.bmp>...\n");
    return 2;
  }
  SDL_Init(0);
  g_audio_mutex = SDL_CreateMutex();
  ParseConfigFile(argv[2]);
  LoadAssets();
  LoadLinkGraphics();
  ZeldaInitialize();
  g_snes_width = g_config.extended_aspect_ratio * 2 + 256;
  g_snes_height = g_config.extend_y ? 240 : 224;
  g_zenv.ppu->extraLeftRight = UintMin(g_config.extended_aspect_ratio, kPpuExtraLeftRight);
  g_wanted_zelda_features = g_config.features0;
  g_ppu_render_flags = g_config.new_renderer * kPpuRenderFlags_NewRenderer |
                       g_config.enhanced_mode7 * kPpuRenderFlags_4x4Mode7 |
                       g_config.extend_y * kPpuRenderFlags_Height240 |
                       g_config.no_sprite_limits * kPpuRenderFlags_NoSpriteLimits;
  ZeldaSetLanguage(g_config.language);
  SaveLoadSlot(kSaveLoad_Load, 256 + atoi(argv[3]));

  uint8 *buf = malloc(g_snes_width * 4 * g_snes_height * 4 * 4);
  int frame = 0;
  for (const char *s = argv[4]; *s; ) {
    int count, buttons;
    s = NextStep(s, &count, &buttons);
    while (count-- > 0) {
      ZeldaRunFrame(buttons);
      frame++;
      int scale = PpuGetCurrentRenderScale(g_zenv.ppu, g_ppu_render_flags);
      int w = g_snes_width * scale, h = g_snes_height * scale;
      ZeldaDrawPpuFrame(buf, w * 4, g_ppu_render_flags);
      for (int i = 5; i < argc; i++)
        if (atoi(argv[i]) == frame)
          WriteBmp(strchr(argv[i], ':') + 1, buf, w, h);
    }
  }
  return 0;
}
