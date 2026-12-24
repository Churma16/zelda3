// This file declares extensions to the base game
#ifndef ZELDA3_FEATURES_H_
#define ZELDA3_FEATURES_H_

#include "types.h"

// Special RAM locations that are unused but I use for compat things.
enum {
  kRam_APUI00 = 0x648,
  kRam_CrystalRotateCounter = 0x649,
  kRam_BugsFixed = 0x64a,
  kRam_Features0 = 0x64c,
  kRam_Features1 = 0x65c,
};

enum {
  // Poly rendered uses correct speed
  kBugFix_PolyRenderer = 1,
  kBugFix_AncillaOverwrites = 1,
  kBugFix_Latest = 1,
};

// Enum values for kRam_Features0
enum {
  kFeatures0_ExtendScreen64 = 1,
  kFeatures0_SwitchLR = 2,
  kFeatures0_TurnWhileDashing = 4,
  kFeatures0_MirrorToDarkworld = 8,
  kFeatures0_CollectItemsWithSword = 16,
  kFeatures0_BreakPotsWithSword = 32,
  kFeatures0_DisableLowHealthBeep = 64,
  kFeatures0_SkipIntroOnKeypress = 128,
  kFeatures0_ShowMaxItemsInYellow = 256,
  kFeatures0_MoreActiveBombs = 512,

  // This is set for visual fixes that don't affect game behavior but will affect ram compare.
  kFeatures0_WidescreenVisualFixes = 1024,

  kFeatures0_CarryMoreRupees = 2048,

  kFeatures0_MiscBugFixes = 4096,

  kFeatures0_CancelBirdTravel = 8192,

  kFeatures0_GameChangingBugFixes = 16384,

  kFeatures0_SwitchLRLimit = 32768,

  kFeatures0_DimFlashes = 65536,
};

// Enum values for kRam_Features1. These are the "modern mode" features of this fork.
// All of them are off by default. See docs/modern-tracker.md.
enum {
  kFeatures1_ItemBar = 1,
  // 2 is free (it was ItemBarPause = 0).
  kFeatures1_WidescreenCamera = 4,
  kFeatures1_WidescreenHud = 8,
  kFeatures1_SeamlessOverworld = 16,
  kFeatures1_ZoomOut = 32,
  kFeatures1_SecretDetector = 64,
  kFeatures1_DetailedMap = 128,
  kFeatures1_MapAllSecrets = 256,
  kFeatures1_LockOn = 512,
  kFeatures1_MinimalHud = 1024,
  kFeatures1_FastTravel = 2048,
  kFeatures1_Jump = 4096,
  kFeatures1_JumpAttack = 8192,
  kFeatures1_ModernMenu = 16384,
  kFeatures1_DarkWorldBird = 32768,
  kFeatures1_Horse = 65536,
  kFeatures1_LockOnToggle = 131072,
};

// These features let Link into the side space of a wide screen: screen x below 0 or from
// 256 up (SW-9 in docs/modern-tracker.md).
#define kFeatures1_LinkInSideSpace (kFeatures1_WidescreenCamera | kFeatures1_SeamlessOverworld)

#define enhanced_features0 (*(uint32*)(g_ram+0x64c))
#define enhanced_features1 (*(uint32*)(g_ram+0x65c))
#define msu_curr_sample (*(uint32*)(g_ram+0x650))
#define msu_volume (*(uint8*)(g_ram+0x654))
#define msu_track (*(uint8*)(g_ram+0x655))
#define hud_inventory_order ((uint8*)(g_ram + 0x225)) // 4x6 bytes
#define hud_cur_item_x (*(uint8*)(g_ram+0x656))
#define hud_cur_item_l (*(uint8*)(g_ram+0x657))
#define hud_cur_item_r (*(uint8*)(g_ram+0x658))

// Modern mode state. Free RAM 0x659-0x66f, see the RAM map in docs/modern-tracker.md.
#define itembar_state (*(uint8*)(g_ram+0x659))
#define itembar_cursor (*(uint8*)(g_ram+0x65a))
#define itembar_timer (*(uint8*)(g_ram+0x65b))
#define itembar_flags (*(uint8*)(g_ram+0x660))
#define itembar_last_frame (*(uint8*)(g_ram+0x661))
// Widescreen camera: how far the overworld camera stays inside an area edge (0 when off),
// and the column loads done in the current edge scroll.
#define ow_cam_margin (*(uint8*)(g_ram+0x662))
#define ow_trans_loads (*(uint8*)(g_ram+0x663))
// Widescreen camera: how far the iris window moves right on a wide screen (src/load_gfx.c).
#define ow_iris_shift (*(int8*)(g_ram+0x66C))
// Seamless overworld (src/seamless.c): bit 0 = the map16 buffer is the window around the
// camera, bit 1 = the camera moves back into the area before an edge transition, bit 2 = the
// BG2 tilemap in VRAM must be drawn again when the camera is inside the area. The window
// is laid out from the cell (16 pixels) seam_base_cx/cy and holds the 64x64 cells from
// seam_win_cx/cy. seam_music_timer counts down to the music change after a handoff.
// seam_sprite_pending has a bit for each sprite slot that a neighbor area spawned and that
// has not run its setup yet.
#define seam_state (*(uint8*)(g_ram+0x664))
#define seam_base_cx (*(uint8*)(g_ram+0x665))
#define seam_base_cy (*(uint8*)(g_ram+0x666))
#define seam_win_cx (*(uint8*)(g_ram+0x667))
#define seam_win_cy (*(uint8*)(g_ram+0x668))
#define seam_music_timer (*(uint8*)(g_ram+0x669))
#define seam_sprite_pending (*(uint16*)(g_ram+0x66A))
// Detailed maps: 1 while the world map (src/detailed_map.c) is open, 2 while the dungeon map
// (src/detailed_dungeon_map.c) is open. Either holds the game.
#define detailmap_state (*(uint8*)(g_ram+0x66D))
// Lock-on (src/lock_on.c): 1 + the sprite slot of the enemy Link is locked on to, or 0.
#define lockon_target (*(uint8*)(g_ram+0x66E))
// Fast travel (src/fast_travel.c): 0, or a bird point chosen on the detailed map (bits 0-2)
// with bit 6 (the flute plays next frame) or bit 7 (the bird was called).
#define fasttravel_state (*(uint8*)(g_ram+0x66F))



extern uint32 g_wanted_zelda_features, g_wanted_zelda_features1;

// Zoom out (key ZoomOut, src/modern.c): the screen shows more of the world. The view is the
// 256x224 SNES screen plus |side| pixels left and right, |top| lines above and |bottom| lines
// below (indoors the SNES screen can sit off the middle, see Zoom_RoomView). |native_side| is the side space of the normal screen. Set at start from the
// config; the zoom fields are 0 when the zoom is off.
typedef struct ZoomView {
  int native_side, native_height;
  int side, top, bottom;
} ZoomView;
extern ZoomView g_zoom;

// Is the zoom on for the game this frame (the seamless overworld or a room runs)?
bool Zoom_Active(void);
// How far the game's sprite ranges reach past the 256x224 screen, in pixels.
int Screen_RangeX(void);
int Screen_RangeY(void);
// The same for each edge of the screen: indoors the view is not centered on the screen.
void Screen_Range(int *left, int *right, int *top, int *bottom);

// Lock-on (key LockOn, src/lock_on.c): the direction Link faces to face the enemy he is
// locked on to (link_direction_facing values). False when there is no lock, or Link's
// direction must not change now.
bool LockOn_Facing(uint8 *dir);
// The bird in the Dark World (key DarkWorldBird, src/fast_travel.c): the flute calls the bird
// there. The key is on and a point is open.
bool DarkBird_CanFly(void);

// Jump (key Jump, src/jump.c). Link's state while he hops is a new value of
// link_player_handler_state, after the game's 31.
enum { kPlayerState_Jump = 31 };
void LinkState_Jump(void);
bool Jump_InAir(void);
// Link's A press found nothing to do: no lift, read, pull or chest. That is where the game
// tries the dash. True: the hop takes the press, and with the boots the dash comes after it.
bool Jump_APressFoundNothing(void);
// At the end of each frame: the hop of an A press that nothing else took starts.
void Jump_AfterFrame(void);
// Is Link in the air above sprite |k|, so it can't touch him?
bool Jump_AboveSprite(int k);
// The damage |dmg| of a sword hit (from kEnemyDamages), doubled in a jump attack.
uint8 Jump_SwordDamage(uint8 dmg);
// The horse (key Horse, src/horse.c).
enum { kHorse_StateBytes = 20 };
// Link's A press, before the game looks for a use of it: A next to the horse gets on, A in
// the saddle gets off. True when the horse took the button.
bool Horse_TakesAPress(void);
// In the saddle Link does not use the Y item.
bool Horse_BlocksItems(void);
// How many pixels Link's picture is above his place (he sits in the saddle), or 0.
uint8 Horse_RideHeight(void);
// Link's speed |speed| (16 is a pixel a frame), as it is in the saddle.
uint8 Horse_RideSpeed(uint8 speed);
// She gallops in this frame and runs down what is in her way: Link's hit box is the dash's.
bool Horse_Charges(void);
// Link's turn on the ground while she leaps: it moves both. False: no leap, his turn runs.
bool Horse_LeapStep(void);
void Horse_BeforeFrame(void);
void Horse_AfterFrame(void);
// Gives the PPU her picture for this frame. Call before the PPU draws the lines.
void Horse_ConfigurePpu(void);
// The title screen's side art (src/title_sides.c, key WideTitleScreen): gives it to the PPU
// while the title picture shows. Call before the PPU draws the lines.
void TitleSides_ConfigurePpu(void);
// Her state, kHorse_StateBytes long, for a snapshot file. Horse_SetState(NULL): the game
// loaded a state that has none, so she is where the save slot's file has her.
void Horse_GetState(uint8 *dst);
void Horse_SetState(const uint8 *src);
// The call tile of the item bar: does it show, and the call.
bool Horse_CanCall(void);
void Horse_Call(void);
const char *Horse_CallName(void);
const char *Horse_Name(void);
// What Link earns with the Master Sword gets a message, once per save slot (src/earned.c).
enum {
  kEarned_Gem = 1,    // the secret gem
  kEarned_Horse = 2,  // the horse
  // Message indexes from here on are ours: + 0 the gem's, + 1 the horse's.
  kEarnedText_Base = 0x7f00,
};
// Writes the text of our message |index| to |dst|, as Text_LoadCharacterBuffer does for the
// game's messages. False when the index is one of the game's.
bool EarnedText_Load(uint16 index, uint8 *dst);
// Was Link told about |what|? Also true while the messages are off.
bool Earned_Told(int what);
// Opens the message about |what| when play allows it and Link was not told. True when it opened.
bool Earned_Tell(int what);
void Earned_AfterFrame(void);
// The test runner turns the messages off, so a script plays without them.
void Earned_SetMessages(bool on);
// Her state as text, for the headless test runner.
void Horse_Describe(char *buf, size_t size);
// The game's OAM keeps 8-bit y and 9-bit x positions, which can't cover the zoomed view.
// A draw helper that has the full position records it for the PPU.
void ZoomOam_Set(OamEnt *oam, uint16 x, uint16 y);
// Entries [first, first + count) take the position nearest to screen (x, y).
void ZoomOam_Near(int first, int count, int x, int y);
// Around the code of one object (a sprite, an ancilla, a garnish): the OAM entries that the
// code changed and did not record take the position nearest to the object, at screen (x, y).
void ZoomOam_BeforeObject(void);
void ZoomOam_AfterObject(int x, int y);
// Entries [oam, oam + count) belong to text on BG3 (the GAME OVER letters, the fairy of the
// choice below them): they move with it when a zoomed frame draws it in its middle.
void ZoomOam_Text(OamEnt *oam, int count);
void ZoomOam_Clear(void);
// Copies the positions of this frame's OAM to the PPU, with the OAM.
void ZoomOam_CopyToPpu(void);
// Sets g_zoom from the normal screen and the ZoomOut percent (100 or less is off).
void Zoom_Setup(int native_side, int native_height, int percent);
// The live zoom (keys ViewZoomIn, ViewZoomOut and ViewZoomReset): -1 zooms in, 1 zooms out
// (more of the world), 0 goes back to the ZoomOut percent of the config. It needs the seamless
// overworld, as the zoom does. While a detailed map is open, the keys zoom the map.
void Zoom_Key(int dir);
// Once per frame, before the game runs: the joypad with the zoom buttons taken out. With |on|
// (key SelectZoom), hold Select and press L to zoom out or R to zoom in. Select alone reaches
// the game when it comes up.
int Zoom_SelectButtons(int input, bool on);
// Once per frame, before the game runs: the view glides toward the zoom the keys chose.
void Zoom_Animate(void);
// Is the view on its way to a new size? The camera then moves faster to keep up.
bool Zoom_Gliding(void);
// The biggest frame the zoom can draw, for the size of a texture or a buffer.
void Zoom_LargestFrame(int *width, int *height);
// Does the PPU draw the zoomed view this frame? Its size in SNES pixels.
bool Zoom_FrameIsZoomed(uint32 render_flags);
void Zoom_FrameSize(uint32 render_flags, int *width, int *height);
// Once per drawn frame, before the PPU setup: where the SNES screen sits in a zoomed frame
// indoors, as a shift from the middle (0 outdoors).
void Zoom_RoomView(bool zoom, int *shift_x, int *shift_y);
// Text and menus are on BG3 at the SNES screen, which a zoomed frame indoors can show off its
// middle. Does the game show them now (a module with text)? The PPU then draws BG3 outside
// the HUD in the middle of the frame (its text shift).
bool Zoom_TextInMiddle(void);
// For the game's rule that puts a text box in the half of the screen without Link: how many
// lines below its place on the SNES screen the text draws, with the view at rest.
int Zoom_TextShiftY(void);
// The side space of a zoomed frame indoors, for PpuSetExtraSideSpace.
void Zoom_RoomSideSpace(int *left, int *right, int *top, int *bottom);
// Once per drawn frame, before the side space and Zoom_ConfigureOutside: the iris of a zoomed
// frame, for the PPU's iris fields (off when |zoom| is false).
void Zoom_ConfigureIris(bool zoom);
// Once per drawn frame, after Zoom_RoomView: the rooms around a zoomed view indoors, for the
// PPU's outsideFill (none when |zoom| is false).
void Zoom_ConfigureOutside(bool zoom);
void Zoom_OnStateLoaded(void);
// Once per drawn frame: where pixel (0, 0) of the SNES screen is in the frame that the player
// sees. After a seamless door it can be above or left of the frame (negative).
void Zoom_SetScreenOrigin(int x, int y);
void Zoom_ScreenOrigin(int *x, int *y);

// Seamless doors (SeamDoor in src/dungeon.c), with the zoomed view in a dungeon. A door or an
// open edge between two rooms, or between the halves of one room, changes sides in one frame
// and with no scroll, when the view shows both sides. Link then walks on through the door by
// himself until the new side's own collision holds him (dungeon submodule 27; its
// subsubmodule is 0 or 1 before the change, then 2 between rooms and 3 inside a room).
enum { kDungeonSubmodule_SeamDoor = 27 };
// Link, the camera and the room before a door or an edge starts its scroll.
typedef struct SeamDoorStart {
  uint16 x, y, cam_x, cam_y, room;
} SeamDoorStart;
SeamDoorStart SeamDoor_Remember(void);
// After a door or an edge started a scroll (submodule 1 or 2): makes it a seamless door when
// the view allows it.
void SeamDoor_TryStart(const SeamDoorStart *s);
// Whether the zoomed view shows room |to| from room |from| and the other way round.
bool Zoom_RoomsShowEachOther(int from, int to);


#endif  // ZELDA3_FEATURES_H_
