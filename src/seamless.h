#ifndef ZELDA3_SEAMLESS_H_
#define ZELDA3_SEAMLESS_H_

#include "types.h"

// Seamless overworld (a modern mode option). See src/seamless.c.

// Game logic: at the end of each overworld frame.
void Seamless_Update(void);
// Game logic: before the game loads an area's map into the map16 buffer.
void Seamless_BeforeMapLoad(void);
// Game logic: before an edge scroll or a mosaic transition changes the area.
void Seamless_BeforeAreaChange(void);
// Game logic: switch to the area that Link walked into. Returns true when the edge transition
// check must not run this frame.
bool Seamless_Handoff(void);
// Game logic: may the edge transition in this direction (8 up, 4 down, 2 left, 1 right) start?
bool Seamless_AllowEdgeTransition(int dir);
// Game logic: may the camera go past this edge of the current area?
// side: 0 top, 1 bottom, 2 left, 3 right.
bool Seamless_EdgeOpen(int side);
// Game logic: the camera must come back inside the area before an edge transition.
bool Seamless_CameraReturns(void);
// The camera moved with no walk of Link's: the game did not load the new edge.
void Seamless_CameraPanned(void);
// Game logic: does the BG2 tilemap in VRAM hold this cell of the map16 buffer (a byte offset)?
// A cell of another area in the window does not have a tilemap slot of its own.
bool Seamless_TilemapHasCell(uint16 pos);
// True while the overworld runs with the feature on.
bool Seamless_Active(void);
// True while the map16 buffer is the window around the camera. The ground of a place is then
// in it only where Seamless_SpriteTileOpen says so.
bool Seamless_HasWindow(void);

// Sprites: is sprite k from another area than the current one? Its spawn point is in that
// area's sprite list, not in the current one.
bool Seamless_SpriteIsForeign(int k);
// Sprites: may a sprite touch the tile at this world pixel? The game treats every tile
// outside the current area as a wall.
bool Seamless_SpriteTileOpen(uint16 x, uint16 y);
// Sprites: the game probes this world pixel for a spawn point, outside the current area.
void Seamless_LoadNeighborSprite(uint16 x, uint16 y);
// Sprites: SpritePrep_LoadProperties set sprite_room of slot k; old_room is its value before.
void Seamless_OnSpritePrep(int k, uint8 old_room);
// Sprites: sprite or overlord k spawned sprite j.
void Seamless_OnSpriteSpawned(int k, int j);
// Sprites: around each sprite's code in Sprite_Main, to know which OAM entries it drew.
void Seamless_BeforeSprite(int k);
void Seamless_AfterSprite(int k);
// Sprites: the game cleared the OAM buffer for a new frame.
void Seamless_OnOamCleared(void);

// Drawing: true when the PPU draws this frame's overworld from the window.
bool Seamless_DrawsOverworld(void);
// Drawing: the side space can show the neighbor areas, up to the world edge.
void Seamless_AdjustSideSpace(int *extra_left, int *extra_right, int *extra_top, int *extra_bottom);
// Zoom out: how far the camera stays inside a side of the area that is the edge of the world
// (0 when the zoom is off or the side is not at the world's edge). |side|: 0 top, 1 bottom,
// 2 left, 3 right.
int Seamless_WorldEdgeMargin(int side);
// Drawing: set up the PPU for this frame. Call before the PPU draws the lines.
void Seamless_ConfigurePpu(void);

// Another feature runs the area loaders on a copy of RAM: the loaders must not touch the
// seamless state.
void Seamless_SetSandbox(bool on);

// After a snapshot load or a reset.
void Seamless_OnStateLoaded(void);

#endif  // ZELDA3_SEAMLESS_H_
