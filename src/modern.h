// Modern mode: optional features of this fork that are off by default.
// See docs/modern-tracker.md for the design and docs/modern-features.md for players.
#ifndef ZELDA3_MODERN_H_
#define ZELDA3_MODERN_H_

#include "types.h"

// Called at the start of each game loop. Returns true when a modern screen
// holds the game still this frame (soft pause). The module code then does not run.
bool Modern_HoldsGameLoop();

// Called around the game code of each frame that runs (not while a modern screen holds the
// game still). They only read RAM, except for the gem's sound effect, the lock-on and the
// fast travel.
void Modern_BeforeFrame();
void Modern_AfterFrame();

// The HUD is on screen (its tilemap holds the LIFE label).
bool ModernHud_Visible();

// Tells the PPU where the HUD is when the HUD goes in the widescreen corners, the zoomed
// view moves it up or the minimal HUD hides it. Called before each PPU frame. Only sets PPU
// drawing fields, never game state.
void ModernHud_ConfigurePpu();
// Minimal HUD: how many lines the HUD has moved up out of the view (0 to 64).
int ModernHud_Slide();

// Draws modern screens on top of the finished PPU frame. |pixels| is the
// 32-bit XRGB frame buffer, |width| and |height| are in SNES pixels and each
// SNES pixel is |scale| x |scale| buffer pixels.
void ModernOverlay_Draw(uint8 *pixels, int pitch, int width, int height, int scale);

// Drawing helpers for the overlay. Coordinates are in SNES pixels.
typedef struct OverlayCtx {
  uint8 *pixels;
  int pitch, width, height, scale;
  int clip_x0, clip_x1;  // Horizontal clip, in SNES pixels.
} OverlayCtx;

// |alpha| is 0 (invisible) to 256 (opaque).
void Overlay_FillRect(OverlayCtx *ctx, int x, int y, int w, int h, uint32 color, int alpha);
void Overlay_FrameRect(OverlayCtx *ctx, int x, int y, int w, int h, int thickness, uint32 color, int alpha);
// Draws one 8x8 BG3 (2bpp) tile from VRAM. |entry| is a BG tilemap entry.
void Overlay_DrawBg3Tile(OverlayCtx *ctx, int x, int y, uint16 entry);
// A color of the SNES palette as XRGB.
uint32 Overlay_CgramToXrgb(uint16 c);
// Draws a 3x5 pixel character. Supports A-Z and 0-9.
void Overlay_DrawChar(OverlayCtx *ctx, int x, int y, char c, uint32 color);

// Detailed world map (src/detailed_map.c), dungeon map (src/detailed_dungeon_map.c) and the
// modern start menu (src/modern_menu.c). They draw at kDetailedMap_Scale times the SNES
// frame size, in place of the PPU frame. detailmap_state says which one is open.
enum { kDetailedMap_Scale = 4 };
enum { kDetailedMap_World = 1, kDetailedMap_Dungeon = 2, kDetailedMap_Menu = 3 };
// True while one of the three, or the file select screen, is open.
bool DetailedMap_IsOpen(void);
// The modern start menu, from the Start button in player control.
void ModernMenu_Open(void);
// The file select screen (src/modern_files.c, key ModernMenu): the game's modules 1 to 4.
bool ModernFiles_IsOpen(void);
void ModernFiles_BeforeFrame(void);
void ModernFiles_AfterFrame(void);
// The game is about to write its save: adds the date, the place and the secrets found.
void ModernFiles_OnSave(void);
// A host program with a settings screen of its own (the iPad and Apple TV apps) sets the first.
// The start menu then has a Settings entry, which sets the second when the player chooses it.
// The host's loop shows the screen and clears it.
extern bool g_host_has_settings, g_host_wants_settings;
// The parts of the frame's width that the device's camera takes at the left and the right. The
// HUD in the corners stays clear of them. The iPhone app sets them; 0 elsewhere.
extern float g_host_side_insets[2];
// A zoom key (Zoom_Key) while a map is open: 1 zooms in as R does, -1 out as L does.
void DetailedMap_ZoomKey(int dir);
void DetailedMap_Open(void);
void DetailedDungeonMap_Open(void);
// After a snapshot has loaded. It can hold an open map, and the map's picture is not in it.
void DetailedMap_OnStateLoaded(void);
bool DetailedMap_HoldsGame(void);
void DetailedMap_Draw(uint8 *pixels, int pitch, int width, int height);
void DetailedMap_RenderWorld(int world, uint8 *pixels, int pitch);  // for tests
// For tests: floor |floor| (0 is the lowest) of dungeon |dung| as the dungeon map draws it.
void DetailedDungeonMap_RenderFloor(int dung, int floor, uint8 *pixels, int pitch, int width, int height);
// Once per frame of play: the fog cells seen and the trail (sidecar data).
void DetailedMap_Record(void);
// The map list's settings (M-6), for both maps: a group of secrets shows, and a secret's mark
// shows (those found, and with MapAllSecrets those left, as the list says).
bool DetailedMap_GroupShown(int group);
bool DetailedMap_MarkShown(int group, bool found);

// Secret detector gem (src/secret_gem.c)
bool SecretGem_Earned(void);
void SecretGem_AfterFrame(void);
void SecretGem_Draw(OverlayCtx *ctx);

// Controller vibration (src/vibration.c, key ControllerVibration).
void Vibration_Setup(bool on);
// After the game code of each frame: reads what happened in the game and may start a pulse.
void Vibration_AfterFrame(void);
// Starts a pulse: a strength of 0-0xffff for the heavy and for the light motor, and a length
// in frames. With the key off, nothing starts one.
void Vibration_Pulse(uint16 low, uint16 high, int frames);
// A short tick: the sword, the bow, the boomerang's catch (ancilla.c), a landing (jump.c).
void Vibration_Tick(uint16 strength, int frames);
// The pulse for the gamepads to play, once per pulse.
bool Vibration_Take(uint16 *low, uint16 *high, uint32 *ms);

// Lock-on (src/lock_on.c). Before and after the game code of each frame: they take and end
// the lock (lockon_target).
// The horse's head, 16x16, for the call tile of the item bar (src/horse.c).
void Horse_DrawIcon(OverlayCtx *ctx, int x, int y);
void LockOn_BeforeFrame(void);
void LockOn_AfterFrame(void);
void LockOn_Draw(OverlayCtx *ctx);

// Companion API (src/companion_api.c): a local HTTP server that only reads the game.
// Init takes the port (0 is off). The main loop polls it once a frame, between frames.
void CompanionApi_Init(int port);
void CompanionApi_Poll(void);
void CompanionApi_Shutdown(void);

// Fast travel and the bird in the Dark World (src/fast_travel.c). |world| is 0 for the Light
// World and 1 for the Dark World.
enum { kFastTravel_Points = 8 };
bool FastTravel_CanCall(void);
// The detailed map of |world| shows the bird's points now.
bool FastTravel_ShowsPoints(int world);
void FastTravel_Point(int world, int k, int *x, int *y, const char **name);
// False for a Dark World point that Link has not been near yet.
bool FastTravel_PointOpen(int world, int k);
void FastTravel_Choose(int k);
void FastTravel_BeforeFrame(void);
void FastTravel_AfterFrame(void);
int FastTravel_MenuPoint(void);
void FastTravel_MenuDone(void);
// The bird in the Dark World (key DarkWorldBird). DarkBird_CanFly is in features.h.
// The bird's map is for a trip in the Dark World.
bool DarkBird_Trip(void);
// The bird's map: point |k| shows and can be chosen.
bool DarkBird_MenuShows(int k);
// The bird's map: the open point at |k|, or the next one in the direction |dir| (-1 or 1).
int DarkBird_MenuStep(int k, int dir);
// The bird's map loads the landing: BeforeLanding while the area is still the one the bird
// took off from, Landing when the record |k| is loaded (it makes it the Dark World's).
void DarkBird_BeforeLanding(void);
void DarkBird_Landing(int k);

// Item bar (src/item_bar.c)
void ItemBar_PlayerControl();
void ItemBar_Update();
bool ItemBar_IsOpen();
// The English name of hud item |item|, in capitals, and of what a bottle holds
// (link_bottle_info).
const char *ItemBar_GetItemName(uint8 item);
const char *ItemBar_GetBottleName(uint8 contents);
void ItemBar_Draw(OverlayCtx *ctx);
void ItemBar_ResetDrawing();

#endif  // ZELDA3_MODERN_H_
