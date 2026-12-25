// Headless test runner. It plays the game without a window or sound, feeds a
// scripted joypad, and saves screenshots. With --verify it also runs the
// original ROM in the emulator and compares RAM every frame (classic mode check).
//
// Build: tools/headless.sh (after `make`). Run it in a game folder that has
// zelda3_assets.dat (and zelda3.sfc for --verify). Use a scratch copy: the game
// can write saves/sram.dat.
//
//   headless_zelda3 --dir <folder> --config <ini> [--ref N | --load N] [--verify]
//                   [--cheat W] [--script "30:,20:R,1:R+RIGHT"] [--frames N]
//                   [--shot FRAME:file.bmp]... [--cheat-at FRAME:W]... [--save-load FRAME]
//                   [--trace N] [--sprites N] [--check-tiles] [--follower FRAME:TYPE]
//                   [--poke FRAME:ADDR:VALUE]... [--dump-ram FRAME:file]
//                   [--bird-points FRAME:BITS] [--horse N] [--horse-call FRAME] [--earned]
//                   [--dump-secrets] [--sidecar] [--dump-map PREFIX] [--dump-dungeon N:PREFIX]
//                   [--watch ADDR]... [--realtime] [--zoom-key FRAME:DIR]... [--vibration]
//                   [--host-settings] [--sram] [--spawn FRAME:TYPE:COUNT]
//
// Script: comma-separated "count:buttons" steps. Buttons are joined with '+':
// B Y SELECT START UP DOWN LEFT RIGHT A X L R. An empty list means no buttons.
//
// --follower gives Link a follower at FRAME, as the game does when one joins
// (TYPE is follower_indicator: 4 old man, 8 dwarf, 10 kiki, 12 purple chest, 13 super bomb).
// --realtime runs at the game's speed, 60 frames a second, for example to watch the companion
// API (CompanionApi in the ini) with curl while it runs.
//
// --bird-points opens the bird's Dark World points at FRAME (key DarkWorldBird): BITS is hex,
// bit k for point k. Without it a point opens when Link comes near it, as in the game.
//
// --horse prints the horse's state (key Horse) every N frames: "horse FRAME: mode ...".
// --horse-call calls her at FRAME, as the call tile of the item bar does.
// --earned leaves the messages on that Link gets with the Master Sword (the secret gem, the
// horse; src/earned.c). Without it they are off, so a script plays without a text box.
//
// --watch prints RAM bytes after each frame, one line per frame: "watch FRAME: ADDR=VALUE ...".
// ADDR is hex. Up to 8.
//
// --zoom-key presses a live zoom key at FRAME, before the frame runs: DIR is -1 (ViewZoomIn),
// 1 (ViewZoomOut) or 0 (ViewZoomReset).
// --vibration prints each pulse for the gamepads (key ControllerVibration, and the secret
// gem's): "vibration FRAME: low LOW high HIGH MS ms", the strengths in hex.
// --sram reads saves/sram.dat first, for the file select screen.
// --spawn puts COUNT sprites of TYPE (hex) around Link at FRAME, in slots 0 and up, and takes
// every other sprite away: a boss with no need for its room.
// --host-settings plays a host with a settings screen of its own, as the iPad and Apple TV apps
// are: the start menu has its Settings entry, and "settings FRAME" prints when the player
// chooses it.
//
// --poke writes a RAM byte at FRAME, before the frame runs. ADDR and VALUE are hex, for
// example 2:F353:2 gives Link the mirror and 2:202:14 puts it on Y. With --verify it writes the
// ROM side's RAM too, so the RAM compare stays in step.

// Reuse the static helpers of the SDL front end (LoadAssets, LoadRom and so on).
// headless.sh writes main_copy.inc: src/main.c with its main() renamed.
#include "main_copy.inc"
#include "overworld.h"
#include "sprite.h"
#include "tagalong.h"
#include "secrets.h"
#include "modern_slot.h"
#include "messaging.h"
#include "snes/snes.h"

extern Snes *g_snes;  // the ROM side of --verify (zelda_cpu_infra.c)

typedef struct Step { int count; uint16 buttons; } Step;

static uint16 ParseButtons(const char *s, const char *end) {
  static const char *const kNames[12] = { "B", "Y", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "A", "X", "L", "R" };
  uint16 r = 0;
  while (s < end) {
    const char *p = s;
    while (p < end && *p != '+') p++;
    int i;
    for (i = 0; i < 12; i++)
      if (strlen(kNames[i]) == (size_t)(p - s) && strncmp(kNames[i], s, p - s) == 0)
        break;
    if (i == 12) {
      fprintf(stderr, "Unknown button: %.*s\n", (int)(p - s), s);
      exit(2);
    }
    r |= 1 << i;
    s = p + (p < end);
  }
  return r;
}

static int ParseScript(const char *s, Step *steps, int max) {
  int n = 0;
  while (*s && n < max) {
    const char *colon = strchr(s, ':');
    if (!colon) { fprintf(stderr, "Bad script step: %s\n", s); exit(2); }
    const char *end = strchr(colon, ',');
    if (!end) end = colon + strlen(colon);
    steps[n].count = atoi(s);
    steps[n].buttons = ParseButtons(colon + 1, end);
    n++;
    s = *end ? end + 1 : end;
  }
  return n;
}

static void WriteBmp(const char *path, const uint8 *pixels, int pitch, int w, int h) {
  FILE *f = fopen(path, "wb");
  if (!f) { fprintf(stderr, "Cannot write %s\n", path); return; }
  uint32 size = 54 + w * h * 4;
  uint8 hdr[54] = { 'B', 'M' };
  *(uint32 *)(hdr + 2) = size;
  *(uint32 *)(hdr + 10) = 54;
  *(uint32 *)(hdr + 14) = 40;
  *(int32 *)(hdr + 18) = w;
  *(int32 *)(hdr + 22) = -h;  // top-down
  *(uint16 *)(hdr + 26) = 1;
  *(uint16 *)(hdr + 28) = 32;
  fwrite(hdr, 1, 54, f);
  for (int y = 0; y < h; y++)
    fwrite(pixels + y * pitch, 4, w, f);
  fclose(f);
}

// Compares the BG2 tilemap in VRAM with the map16 data of the current overworld area,
// for every 8x8 tile on screen (with the widescreen sides) that lies inside the area.
// Returns the number of tiles that differ. Only for the overworld when no scroll runs.
static int CheckOverworldTiles(int frame, int *checked) {
  if (main_module_index != 9 || submodule_index != 0 || BYTE(overworld_screen_index) >= 0x80)
    return 0;
  Ppu *ppu = g_zenv.ppu;
  int e = ppu->extraLeftRight;
  // The game's own tilemap covers the normal screen (a zoomed view draws more from the
  // seamless tile grid).
  int x0 = BG2HOFS_copy2 - IntMin(ppu->extraLeftCur, g_zoom.native_side);
  int x1 = BG2HOFS_copy2 + 256 + IntMin(ppu->extraRightCur, g_zoom.native_side);
  int y0 = BG2VOFS_copy2, y1 = BG2VOFS_copy2 + 224;
  int ax = ow_scroll_vars0.xstart, ay = ow_scroll_vars0.ystart;
  int size = overworld_area_is_big ? 1024 : 512;
  const uint16 *map8 = GetMap16toMap8Table();
  const uint16 *map16 = (const uint16 *)&g_ram[0x2000];
  int bad = 0, bx0 = 1 << 30, bx1 = -1, by0 = 1 << 30, by1 = -1;
  (void)e;
  for (int y = y0 & ~7; y < y1; y += 8) {
    for (int x = x0 & ~7; x < x1; x += 8) {
      if (x < ax || x >= ax + size || y < ay || y >= ay + size)
        continue;
      int m16 = map16[((y - ay) >> 4) * 64 + ((x - ax) >> 4)];
      uint16 want = map8[m16 * 4 + ((y >> 3) & 1) * 2 + ((x >> 3) & 1)];
      int tx = (x >> 3) & 63, ty = (y >> 3) & 63;
      int adr = ppu->bgLayer[1].tilemapAdr + (ty & 31) * 32 + (tx & 31) + (tx & 32 ? 0x400 : 0) + (ty & 32 ? 0x800 : 0);
      uint16 have = ppu->vram[adr & 0x7fff];
      (*checked)++;
      if (have != want) {
        if (bad < 3)
          printf("frame %d: tile at %d,%d is %04x, map16 says %04x (cam %d)\n", frame, x, y, have, want, BG2HOFS_copy2);
        bad++;
        bx0 = x < bx0 ? x : bx0, bx1 = x > bx1 ? x : bx1;
        by0 = y < by0 ? y : by0, by1 = y > by1 ? y : by1;
      }
    }
  }
  if (bad)
    printf("frame %d: %d wrong tiles in x %d..%d, y %d..%d\n", frame, bad, bx0, bx1, by0, by1);
  return bad;
}

// One line about the module, the area, Link and the camera. (at: the frame's top left corner in
// the dungeon, with the zoom.)
static void PrintState(int frame) {
  if (player_is_indoors) {
    int x, y;
    Zoom_ScreenOrigin(&x, &y);
    printf("frame %d: module %d.%d room %x link %d,%d cam %d,%d bounds-x %d %d %d %d bounds-y %d %d %d %d quad %d,%d up %d dir %d ssm %d view %d,%d,%d,%d at %d,%d\n",
           frame, main_module_index, submodule_index, dungeon_room_index, link_x_coord, link_y_coord,
           BG2HOFS_copy2, BG2VOFS_copy2, room_bounds_x.a0, room_bounds_x.b0, room_bounds_x.a1, room_bounds_x.b1,
           room_bounds_y.a0, room_bounds_y.b0, room_bounds_y.a1, room_bounds_y.b1, quadrant_fullsize_x, quadrant_fullsize_y,
           dung_cur_quadrant_upload, overworld_screen_transition, subsubmodule_index, g_zenv.ppu->extraLeftCur, g_zenv.ppu->extraRightCur, g_zenv.ppu->extraTopCur, g_zenv.ppu->extraBottomCur,
           BG2HOFS_copy2 - x, BG2VOFS_copy2 - y);
    return;
  }
  printf("frame %d: module %d.%d area %02x link %d,%d cam %d,%d cam-x %d..%d side %d,%d src %x dst %x var2 %x\n",
         frame, main_module_index, submodule_index, BYTE(overworld_screen_index), link_x_coord, link_y_coord,
         BG2HOFS_copy2, BG2VOFS_copy2, ow_scroll_vars0.xstart, ow_scroll_vars0.xend,
         g_zenv.ppu->extraLeftCur, g_zenv.ppu->extraRightCur, map16_load_src_off, map16_load_dst_off, map16_load_var2);
}

// One line with the live sprites: slot:type@area(x,y), and the overlords. A '!' marks a
// sprite of another area whose sprite graphics or palette differ from the current area's.
// "=N" is its sprite_state when that is not 9, the normal one (6 dies, 8 starts).
static void PrintSprites(int frame) {
  int cur = BYTE(overworld_screen_index);
  printf("frame %d: area %02x cam %d,%d sprites", frame, cur, BG2HOFS_copy2, BG2VOFS_copy2);
  for (int k = 15; k >= 0; k--) {
    if (!sprite_state[k])
      continue;
    int r = sprite_room[k] & 0x7f;
    bool other = !player_is_indoors && r != cur &&
        (overworld_sprite_gfx[r] != overworld_sprite_gfx[cur] ||
         overworld_sprite_palettes[r] != overworld_sprite_palettes[cur]);
    printf(" %d:%02x@%02x(%d,%d)%s", k, sprite_type[k], sprite_room[k],
           sprite_x_lo[k] | sprite_x_hi[k] << 8, sprite_y_lo[k] | sprite_y_hi[k] << 8, other ? "!" : "");
    if (sprite_state[k] != 9)
      printf("=%d", sprite_state[k]);
  }
  printf(" | overlords");
  for (int k = 7; k >= 0; k--) {
    if (overlord_type[k])
      printf(" %d:%02x@%02x", k, overlord_type[k], overlord_spawned_in_area[k]);
  }
  // OAM entries that the PPU draws with another area's sprite data (seamless overworld).
  int nsrc = 0;
  for (int i = 0; i < 128; i++)
    nsrc += g_zenv.ppu->seamLayer != 0 && g_zenv.ppu->seamObjSrc[i] != 0;
  printf(" | oam from other areas %d", nsrc);
  if (follower_indicator) {
    int t = tagalong_var2 & 0x1f;
    printf(" | follower %d at %d,%d%s", follower_indicator,
           follower_dropped ? saved_tagalong_x : tagalong_x_lo[t] | tagalong_x_hi[t] << 8,
           follower_dropped ? saved_tagalong_y : tagalong_y_lo[t] | tagalong_y_hi[t] << 8,
           follower_dropped ? " dropped" : "");
  }
  printf("\n");
}

int main(int argc, char **argv) {
  const char *dir = ".", *config = NULL, *script = "", *cheats = "";
  int ref = -1, load = -1, frames = 0, nshots = 0, trace = 0, sprites = 0, check_frames = 0, bad_frames = 0, bad_tiles = 0, checked = 0;
  int horse = 0, horse_call = -1;
  bool check_tiles = false;
  bool verify = false, realtime = false;
  bool dump_secrets = false;
  int spawn_frame = -1, spawn_type = 0, spawn_count = 0;
  bool sidecar = false, earned = false, vibration = false, sram = false;
  const char *dump_map = NULL, *dump_dungeon = NULL;
  int shot_frame[64], cheat_frame[8], ncheats = 0, save_load_frame = 0;
  int ram_frame = -1;
  const char *ram_path = NULL;
  int follower_frame = 0, follower_type = 0;
  int poke_frame[64], poke_addr[64], poke_value[64], npokes = 0;
  int bird_frame = -1, bird_bits = 0;
  int watch_addr[8], nwatch = 0;
  int zoom_frame[16], zoom_dir[16], nzooms = 0;
  const char *shot_path[64];
  char cheat_at[8];

  for (int i = 1; i < argc; i++) {
    const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
    if (!strcmp(a, "--dir") && v) dir = v, i++;
    else if (!strcmp(a, "--config") && v) config = v, i++;
    else if (!strcmp(a, "--ref") && v) ref = atoi(v), i++;
    else if (!strcmp(a, "--load") && v) load = atoi(v), i++;
    else if (!strcmp(a, "--script") && v) script = v, i++;
    else if (!strcmp(a, "--frames") && v) frames = atoi(v), i++;
    else if (!strcmp(a, "--cheat") && v) cheats = v, i++;
    else if (!strcmp(a, "--trace") && v) trace = atoi(v), i++;
    else if (!strcmp(a, "--sprites") && v) sprites = atoi(v), i++;
    else if (!strcmp(a, "--horse") && v) horse = atoi(v), i++;
    else if (!strcmp(a, "--horse-call") && v) horse_call = atoi(v), i++;
    else if (!strcmp(a, "--check-tiles")) check_tiles = true;
    else if (!strcmp(a, "--verify")) verify = true;
    else if (!strcmp(a, "--realtime")) realtime = true;
    else if (!strcmp(a, "--dump-secrets")) dump_secrets = true;
    else if (!strcmp(a, "--sidecar")) sidecar = true;
    else if (!strcmp(a, "--earned")) earned = true;
    else if (!strcmp(a, "--sram")) sram = true;
    else if (!strcmp(a, "--vibration")) vibration = true;
    else if (!strcmp(a, "--spawn") && v) sscanf(v, "%d:%x:%d", &spawn_frame, &spawn_type, &spawn_count), i++;
    else if (!strcmp(a, "--host-settings")) g_host_has_settings = true;
    else if (!strcmp(a, "--dump-map") && v) dump_map = v, i++;
    else if (!strcmp(a, "--dump-dungeon") && v && strchr(v, ':')) dump_dungeon = v, i++;
    else if (!strcmp(a, "--save-load") && v) save_load_frame = atoi(v), i++;
    else if (!strcmp(a, "--follower") && v && strchr(v, ':')) {
      follower_frame = atoi(v);
      follower_type = atoi(strchr(v, ':') + 1);
      i++;
    }
    else if (!strcmp(a, "--bird-points") && v && sscanf(v, "%d:%x", &bird_frame, &bird_bits) == 2) i++;
    else if (!strcmp(a, "--poke") && v && npokes < 64 &&
             sscanf(v, "%d:%x:%x", &poke_frame[npokes], &poke_addr[npokes], &poke_value[npokes]) == 3 &&
             poke_addr[npokes] < 0x20000) {
      npokes++;
      i++;
    }
    else if (!strcmp(a, "--zoom-key") && v && nzooms < 16 &&
             sscanf(v, "%d:%d", &zoom_frame[nzooms], &zoom_dir[nzooms]) == 2) {
      nzooms++;
      i++;
    }
    else if (!strcmp(a, "--watch") && v && nwatch < 8 && sscanf(v, "%x", &watch_addr[nwatch]) == 1 &&
             watch_addr[nwatch] < 0x20000) {
      nwatch++;
      i++;
    }
    else if (!strcmp(a, "--cheat-at") && v && ncheats < 8 && strchr(v, ':')) {
      cheat_frame[ncheats] = atoi(v);
      cheat_at[ncheats++] = strchr(v, ':')[1];
      i++;
    }
    else if (!strcmp(a, "--dump-ram") && v && strchr(v, ':')) {
      // The game's RAM (128 KB) after FRAME, for comparing two runs.
      ram_frame = atoi(v), ram_path = strchr(v, ':') + 1;
      i++;
    }
    else if (!strcmp(a, "--shot") && v && nshots < 64) {
      shot_frame[nshots] = atoi(v);
      const char *c = strchr(v, ':');
      shot_path[nshots++] = c ? c + 1 : "shot.bmp";
      i++;
    } else {
      fprintf(stderr, "Unknown argument: %s\n", a);
      return 2;
    }
  }
  if (chdir(dir) != 0) { fprintf(stderr, "Cannot enter %s\n", dir); return 2; }

  Step steps[256];
  int nsteps = ParseScript(script, steps, 256), script_frames = 0;
  for (int i = 0; i < nsteps; i++)
    script_frames += steps[i].count;
  if (frames < script_frames)
    frames = script_frames;

  SDL_Init(0);
  g_audio_mutex = SDL_CreateMutex();
  ParseConfigFile(config);
  LoadAssets();
  LoadLinkGraphics();
  ZeldaInitialize();
  ModernSlot_SetFileAccess(sidecar);
  if (sram)
    ZeldaReadSram();
  Earned_SetMessages(earned);
  g_zenv.ppu->extraLeftRight = UintMin(g_config.extended_aspect_ratio, 96);
  g_snes_width = (g_config.extended_aspect_ratio * 2 + 256);
  g_snes_height = (g_config.extend_y ? 240 : 224);
  Zoom_Setup(g_zenv.ppu->extraLeftRight, g_snes_height, g_config.zoom_out);
  CompanionApi_Init(g_config.companion_api);
  Vibration_Setup(g_config.controller_vibration);
  g_wanted_zelda_features = g_config.features0;
  g_wanted_zelda_features1 = g_config.features1;
  g_ppu_render_flags = g_config.new_renderer * kPpuRenderFlags_NewRenderer |
                       g_config.enhanced_mode7 * kPpuRenderFlags_4x4Mode7 |
                       g_config.extend_y * kPpuRenderFlags_Height240 |
                       g_config.no_sprite_limits * kPpuRenderFlags_NoSpriteLimits;
  ZeldaSetLanguage(g_config.language);
  bool emu_ok = verify && LoadRom("zelda3.sfc");
  // Boot both sides first, so the emulated CPU reaches its main loop before a snapshot loads.
  if (emu_ok)
    for (int i = 0; i < 2; i++)
      ZeldaRunFrame(0);

  if (ref >= 0)
    SaveLoadSlot(kSaveLoad_Load, 256 + ref);
  else if (load >= 0)
    SaveLoadSlot(kSaveLoad_Load, load);

  int zoom_w, zoom_h;
  Zoom_LargestFrame(&zoom_w, &zoom_h);
  uint8 *buf = malloc(IntMax(g_snes_width * 4, zoom_w) * 4 * IntMax(g_snes_height * 4, zoom_h) * 4);
  int step = 0, step_left = nsteps ? steps[0].count : 0;
  for (int frame = 1; frame <= frames; frame++) {
    uint16 input = 0;
    while (step < nsteps && step_left == 0)
      step_left = ++step < nsteps ? steps[step].count : 0;
    if (step < nsteps) {
      input = steps[step].buttons;
      step_left--;
    }
    // Cheats go in after the snapshot has loaded and the features are set.
    if (frame == 2)
      for (const char *c = cheats; *c; c++)
        PatchCommand(*c);
    for (int i = 0; i < ncheats; i++)
      if (cheat_frame[i] == frame)
        PatchCommand(cheat_at[i]);
    if (frame == bird_frame)
      ModernSlot_Data()->bird_points = bird_bits;
    if (frame == horse_call)
      Horse_Call();
    for (int i = 0; i < npokes; i++) {
      if (poke_frame[i] == frame) {
        g_ram[poke_addr[i]] = poke_value[i];
        if (verify && g_snes)  // the ROM side too, so the RAM compare stays in step
          g_snes->ram[poke_addr[i]] = poke_value[i];
      }
    }
    // Save a snapshot and load it again at once, as a player can with F1 and Shift+F1.
    if (frame == save_load_frame) {
      SaveLoadSlot(kSaveLoad_Save, 9);
      SaveLoadSlot(kSaveLoad_Load, 9);
    }
    if (frame == follower_frame) {
      follower_indicator = follower_type;
      follower_dropped = 0;
      tagalong_var5 = 0;
      LoadFollowerGraphics();
      Follower_Initialize();
    }
    for (int i = 0; i < nzooms; i++)
      if (zoom_frame[i] == frame)
        Zoom_Key(zoom_dir[i]);
    input = Zoom_SelectButtons(input, g_config.select_zoom);
    Zoom_Animate();
    ZeldaRunFrame(input);
    CompanionApi_Poll();
    if (frame == spawn_frame) {
      memset(sprite_state, 0, 16);
      for (int k = 0; k < IntMin(spawn_count, 16); k++) {
        sprite_type[k] = spawn_type;
        Sprite_SetX(k, link_x_coord + (k & 1 ? 40 : -40) + (k >> 2) * 24);
        Sprite_SetY(k, link_y_coord + (k & 2 ? 40 : -40));
        sprite_floor[k] = link_is_on_lower_level;
        sprite_N[k] = 0xff, sprite_subtype[k] = 0;  // no place in the room's own list
        sprite_state[k] = 8;                        // the game prepares it in the next frame
      }
    }
    if (realtime)
      usleep(16667);

    // Draw every frame like the real game, so overlay animations advance.
    int scale = PpuGetCurrentRenderScale(g_zenv.ppu, g_ppu_render_flags);
    int fw, fh;
    Zoom_FrameSize(g_ppu_render_flags, &fw, &fh);
    int w = fw * scale, h = fh * scale, pitch = w * 4;
    if (enhanced_features1 && DetailedMap_IsOpen()) {
      w = g_snes_width * kDetailedMap_Scale, h = g_snes_height * kDetailedMap_Scale, pitch = w * 4;
      DetailedMap_Draw(buf, pitch, w, h);
    } else {
      ZeldaDrawPpuFrame(buf, pitch, g_ppu_render_flags);
      ModernOverlay_Draw(buf, pitch, fw, fh, scale);
    }
    if (trace && frame % trace == 0)
      PrintState(frame);
    if (sprites && frame % sprites == 0)
      PrintSprites(frame);
    uint16 vib_low, vib_high;
    uint32 vib_ms;
    if (vibration && Vibration_Take(&vib_low, &vib_high, &vib_ms))
      printf("vibration %d: low %04x high %04x %u ms\n", frame, vib_low, vib_high, vib_ms);
    if (g_host_wants_settings) {
      g_host_wants_settings = false;
      printf("settings %d\n", frame);
    }
    if (horse && frame % horse == 0) {
      char text[128];
      Horse_Describe(text, sizeof(text));
      printf("horse %d: %s link %d,%d\n", frame, text, link_x_coord, link_y_coord);
    }
    if (nwatch) {
      printf("watch %d:", frame);
      for (int i = 0; i < nwatch; i++)
        printf(" %x=%x", watch_addr[i], g_ram[watch_addr[i]]);
      printf("\n");
    }
    if (check_tiles) {
      int before = checked, bad = CheckOverworldTiles(frame, &checked);
      check_frames += checked != before;
      bad_frames += bad != 0;
      bad_tiles += bad;
    }
    for (int i = 0; i < nshots; i++) {
      if (shot_frame[i] == frame) {
        WriteBmp(shot_path[i], buf, pitch, w, h);
        printf("frame %d: saved %s\n", frame, shot_path[i]);
      }
    }
    if (frame == ram_frame) {
      FILE *f = fopen(ram_path, "wb");
      if (f) {
        fwrite(g_ram, 1, 0x20000, f);
        fclose(f);
        printf("frame %d: saved %s\n", frame, ram_path);
      }
    }
  }
  if (check_tiles)
    printf("tile check: %d frames, %d tiles checked, %d frames with wrong tiles, %d wrong tiles\n",
           check_frames, checked, bad_frames, bad_tiles);
  if (verify)
    printf("ram compare: %s\n", emu_ok && !enhanced_features0 && !enhanced_features1 ?
           "active (classic mode)" : "skipped (features on)");
  if (dump_map) {
    // The detailed map's picture of both worlds, at one pixel per world pixel (M-0).
    uint8 *map = malloc(4096 * 4096 * 4);
    char path[512];
    for (int world = 0; world < 2; world++) {
      DetailedMap_RenderWorld(world, map, 4096 * 4);
      snprintf(path, sizeof(path), "%s-%s.bmp", dump_map, world ? "dark" : "light");
      WriteBmp(path, map, 4096 * 4, 4096, 4096);
      printf("saved %s\n", path);
    }
    free(map);
  }
  if (dump_dungeon) {
    // Each floor of dungeon N as the detailed dungeon map draws it (M-8), at the last frame.
    int dung = atoi(dump_dungeon), below, above;
    DungeonMap_GetFloors(dung, &below, &above);
    int w = g_snes_width * kDetailedMap_Scale, h = g_snes_height * kDetailedMap_Scale;
    uint8 *img = malloc(w * h * 4);
    char path[512];
    for (int f = 0; f < below + above; f++) {
      DetailedDungeonMap_RenderFloor(dung, f, img, w * 4, w, h);
      snprintf(path, sizeof(path), "%s-%d-%d.bmp", strchr(dump_dungeon, ':') + 1, dung, f);
      WriteBmp(path, img, w * 4, w, h);
      printf("saved %s\n", path);
    }
    free(img);
  }
  if (dump_secrets) {
    // The secret list (G-1) and what the save has found, at the last frame.
    static const char *const kKinds[] = { "heart", "chest", "bigchest", "hole", "portal", "stairs", "bombwall", "potkey" };
    int n = Secrets_Count(), total[kSecretGroups] = { 0 }, found[kSecretGroups] = { 0 };
    for (int i = 0; i < n; i++) {
      const Secret *s = Secrets_Get(i);
      bool f = Secrets_IsFound(i);
      total[s->group]++, found[s->group] += f;
      printf("secret %3d: %-8s %s %03x x=%4d y=%4d idx=%d pos=%04x %s", i, kKinds[s->kind],
             s->indoors ? "room" : "area", s->where, s->x, s->y, s->index, s->pos, f ? "found" : "-");
      if (s->map_world == kSecrets_NoPlace)
        printf(" map=none\n");
      else
        printf(" map=%c%d,%d", s->map_world ? 'D' : 'L', s->map_x, s->map_y);
      if (s->dungeon == kSecrets_NoDungeon)
        printf("\n");
      else
        printf(" dungeon=%d\n", s->dungeon);
    }
    printf("secrets: area %02x room %03x indoors %d slot %d\n", BYTE(overworld_screen_index), dungeon_room_index,
           player_is_indoors, srm_var1 / 2);
    printf("secrets: %d; heart pieces %d/%d, chests %d/%d, hidden %d/%d, pot keys %d/%d found\n", n,
           found[0], total[0], found[1], total[1], found[2], total[2], found[3], total[3]);
  }
  printf("ran %d frames, module %d.%d, features0 %x, features1 %x, items y=%d x=%d l=%d, link %d,%d\n",
         frames, main_module_index, submodule_index, enhanced_features0, enhanced_features1,
         hud_cur_item, hud_cur_item_x, hud_cur_item_l, link_x_coord, link_y_coord);
  CompanionApi_Shutdown();
  return 0;
}
