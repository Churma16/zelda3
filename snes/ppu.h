
#ifndef ZELDA3_SNES_PPU_H_
#define ZELDA3_SNES_PPU_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "snes/saveload.h"
typedef struct Ppu Ppu;

#include "src/types.h"

typedef struct BgLayer {
  uint16_t hScroll;
  uint16_t vScroll;
  // -- snapshot starts here
  bool tilemapWider;
  bool tilemapHigher;
  uint16_t tilemapAdr;
  // -- snapshot ends here
  uint16_t tileAdr;
} BgLayer;

enum {
  kPpuXPixels = 256 + kPpuExtraLeftRight * 2,
  // The side art (sideArt): its first line, its rows, and its columns on each side.
  kPpuSideArtLine = 32,
  kPpuSideArtRows = 144,
  kPpuSideArtCols = 96,
  // Seamless overworld: the tile grid covers the widest and highest screen, plus one tile.
  kPpuSeamCols = kPpuXPixels / 8 + 2,
  kPpuSeamRows = (224 + kPpuExtraTopMax * 2) / 8 + 2,
  kPpuSeamSources = 16,
  // A grid tile with this source draws from the layer's own tilemap.
  kPpuSeamNative = 0xff,
  kPpuActors = 4,
  // Ppu.seamObjPixelSrc of an actor's pixel.
  kPpuActorSrc = 0xff,
};

// An actor: a picture that draws among the sprites, with its own pixels and colors (the
// horse). x and y are the top left on the SNES screen, as a sprite's position, and can be
// outside it. pixels holds w * h bytes: 0 is empty, 1 to 15 is a color of Ppu.actorCgram.
// prio is a sprite's priority (0 to 3). A front actor draws over the sprites, the others
// draw behind them.
typedef struct PpuActor {
  int16_t x, y;
  uint8_t w, h;
  uint8_t prio;
  bool hflip, front;
  const uint8_t *pixels;
} PpuActor;

// Seamless overworld: the character data and colors of one area that is not the current one.
// chr replaces the VRAM words [Ppu.seamChrFirst, Ppu.seamChrEnd) and cgram the BG colors.
// objChr replaces the VRAM words [Ppu.seamObjChrFirst, Ppu.seamObjChrEnd) and objCgram the
// sprite colors (CGRAM 128-255), for the sprites of that area.
typedef struct PpuSeamSource {
  const uint16_t *chr;
  uint16_t cgram[128];
  const uint16_t *objChr;
  uint16_t objCgram[128];
} PpuSeamSource;

// One run of pixels in a row of the side art (Ppu.sideArt). With row == 0: `count` pixels
// with the CGRAM index `a`. Else: `count` pixels of BG2 itself, from column `a` on, in the
// art's row `row - 1` (SNES line kPpuSideArtLine + row - 1).
typedef struct PpuSideRun {
  uint8_t count, a, row;
} PpuSideRun;

typedef uint16_t PpuZbufType;

typedef struct PpuPixelPrioBufs {
  // This holds the prio in the upper 8 bits and the color in the lower 8 bits.
  PpuZbufType data[kPpuXPixels];
} PpuPixelPrioBufs;

enum {
  kPpuRenderFlags_NewRenderer = 1,
  // Render mode7 upsampled by 4x4
  kPpuRenderFlags_4x4Mode7 = 2,
  // Use 240 height instead of 224
  kPpuRenderFlags_Height240 = 4,
  // Disable sprite render limits
  kPpuRenderFlags_NoSpriteLimits = 8,
};


struct Ppu {
  bool lineHasSprites;
  uint8_t lastBrightnessMult;
  uint8_t lastMosaicModulo;
  uint8_t renderFlags;
  uint32_t renderPitch;
  uint8_t *renderBuffer;
  uint16_t extraLeftCur, extraRightCur, extraLeftRight, extraBottomCur;
  // Zoom out (a modern mode option, set by the game each frame): extraTop lines above the SNES
  // screen, of which the lowest extraTopCur show. extraBottomCur is at most extraBottomMax.
  // lineHidden is set while a line outside the shown space draws (only HUD pixels stay).
  uint16_t extraTop, extraTopCur, extraBottomMax;
  bool lineHidden;
  // Zoom out: the SNES screen sits frameShiftX pixels right of the middle of the frame. The frame
  // has extraLeftRight + frameShiftX pixels on the left of it and extraLeftRight - frameShiftX on
  // the right. Indoors this centers the view on the room.
  int16_t frameShiftX;
  // Zoom out: the HUD rows of BG3 draw hudShiftY lines higher, at the top of the zoomed view.
  // The game cuts hudCutLeft and hudCutRight pixels off the sides of the frame (a view that
  // does not hold the whole SNES screen), so the HUD in the corners draws that far inside.
  int16_t hudShiftY;
  int16_t hudCutLeft, hudCutRight;
  // Zoom out (set by the game each frame): text in the middle of the frame. BG3 outside the
  // HUD rows (text boxes, menus) and the sprites with objPosMode 3 draw textShiftX pixels
  // right of and textShiftY lines below their place on the SNES screen, also where the frame
  // hides the other layers. Both 0 is off. Not part of save states.
  int16_t textShiftX, textShiftY;
  // Zoom out (set by the game each frame): the iris over the whole frame. While irisOn, window
  // 1 is an ellipse around (irisX, irisY) of the SNES screen, irisRadiusY lines high above and
  // below it and irisRadiusX pixels wide to each side. It is on every line of the frame and
  // can pass the sides of the SNES screen, which the window registers (224 lines of 8-bit
  // positions) can not. irisLeft and irisRight are its span [left, right) on the line that
  // draws. Not part of save states.
  bool irisOn;
  int16_t irisX, irisY, irisRadiusX, irisRadiusY;
  int16_t irisLeft, irisRight;
  // Zoom out (set with the OAM each frame): the screen position of each OAM entry when
  // objPosOn. objPosMode 0 = from the OAM bytes, 1 = exactly (objPosX, objPosY), 2 = the
  // position of the OAM bytes that is nearest to (objPosX, objPosY), 3 = from the OAM bytes,
  // moved by the text shift. Not part of save states.
  bool objPosOn;
  uint8_t objPosMode[128];
  int16_t objPosX[128], objPosY[128];
  // HUD in the corners (a modern mode option, set by the game each frame). On BG3 tilemap rows
  // [hudRowFirst, hudRowEnd) of the tilemap at hudTilemapAdr, the tiles left of column
  // hudSplitCol move to the left edge of the side space and the rest move to the right edge.
  // hudSplitCol 0 is off. hudRowEnd 0: BG3 has no HUD rows this frame. These are not part of
  // save states.
  uint16_t hudTilemapAdr;
  uint8_t hudSplitCol, hudRowFirst, hudRowEnd;
  bool lineHasHud;
  // Seamless overworld (a modern mode option, set by the game each frame). When seamLayer is not
  // 0, BG layer seamLayer - 1 takes its tiles from seamTiles, which covers the screen in world
  // tiles from (seamTileX, seamTileY). The layer pixel at screen (x, y) is world pixel
  // (x + seamScrollX, y + seamScrollY). A tile with source n in 1..kPpuSeamSources takes the
  // character data and colors of seamSource[n - 1]; source 0 uses VRAM and CGRAM. seamPixelSrc
  // keeps the source of each layer pixel of the line for the color lookup. An OAM entry with
  // seamObjSrc n draws with the sprite data of seamSource[n - 1], and seamObjPixelSrc keeps the
  // source of each sprite pixel of the line. These are not part of save states.
  uint8_t seamLayer;
  int32_t seamScrollX, seamScrollY, seamTileX, seamTileY;
  uint16_t seamChrFirst, seamChrEnd, seamObjChrFirst, seamObjChrEnd;
  const PpuSeamSource *seamSource[kPpuSeamSources];
  uint16_t seamTiles[kPpuSeamRows][kPpuSeamCols];
  uint8_t seamTileSrc[kPpuSeamRows][kPpuSeamCols];
  uint8_t seamPixelSrc[2][kPpuXPixels];
  uint8_t seamObjSrc[128];
  uint8_t seamObjPixelSrc[kPpuXPixels];
  // Actors (a modern mode option, set by the game each frame): the first actorCount of
  // actors draw in sprite colors of their own, actorCgram. An actor's pixel has the source
  // kPpuActorSrc in seamObjPixelSrc. lineHasActors is set when the line that draws has one.
  // They draw only with the new renderer. Not part of save states.
  uint8_t actorCount;
  bool lineHasActors;
  PpuActor actors[kPpuActors];
  uint16_t actorCgram[16];
  // A sky on BG1 that shows in the backdrop: the pyramid's, and Death Mountain's clouds.
  // seamSkySrc is the pyramid's source (0 for none). Without seamSkyHere, a backdrop pixel of
  // the main screen with that source shows the BG1 pixel at (x + seamSkyScrollX,
  // y + seamSkyScrollY) in the colors of the source. With seamSkyHere the subscreen adds the
  // sky (BG1 at the same scroll) to the backdrop, so the backdrop pixels of the sources not in
  // seamSkyKeep (bit k - 1 for source k) become BG2 pixels of color 0, which the color math
  // leaves alone. Not part of save states.
  uint8_t seamSkySrc;
  bool seamSkyHere;
  uint16_t seamSkyKeep;
  int32_t seamSkyScrollX, seamSkyScrollY;
  float mode7PerspectiveLow, mode7PerspectiveHigh;
  // Window shift (a modern mode option, set by the game each frame): the windows are drawn
  // windowShift pixels to the right, so they can reach the side space. Not part of save states.
  int16_t windowShift;
  // Zoom out indoors (set by the game each frame): when not NULL, the frame outside the shown
  // space takes its pixels from this function instead of black, and the HUD draws over them.
  // It fills dst[0, n) with the pixels x to x + n - 1 of the frame on line |line| (1 is the
  // first SNES line). Not part of save states.
  void (*outsideFill)(int line, int x, int n, uint32_t *dst);
  // The sprites of the line show over those pixels (Link in a doorway between two rooms).
  // When not NULL, this sets front[i] where the pixel covers them, as a BG tile with priority
  // does (a door frame). Sprites of priority 3 show over all.
  void (*outsideFront)(int line, int x, int n, uint8_t *front);
  // Side art (a modern mode option, set by the game each frame): BG2's picture goes on in the
  // side space. When not NULL, sideArt holds the runs of kPpuSideArtRows rows, and
  // sideArtRows the index of each row's first run. A row is 2 * kPpuSideArtCols pixels: those
  // left of the SNES screen, then those right of it. The first row is SNES line
  // kPpuSideArtLine. Side space past the art stays empty. It draws only with the new
  // renderer. Not part of save states.
  const PpuSideRun *sideArt;
  const uint16_t *sideArtRows;

  // TMW / TSW etc
  uint8 screenEnabled[2];
  uint8 screenWindowed[2];
  uint8 mosaicEnabled;
  uint8 mosaicSize;
  // object/sprites
  uint16_t objTileAdr1;
  uint16_t objTileAdr2;
  uint8_t objSize;
  // Window
  uint8_t window1left;
  uint8_t window1right;
  uint8_t window2left;
  uint8_t window2right;
  uint32_t windowsel;

  // color math
  uint8_t clipMode;
  uint8_t preventMathMode;
  bool addSubscreen;
  bool subtractColor;
  bool halfColor;
  uint8 mathEnabled;
  uint8_t fixedColorR, fixedColorG, fixedColorB;
  // settings
  bool forcedBlank;
  uint8_t brightness;
  uint8_t mode;

  // vram access
  uint16_t vramPointer;
  uint16_t vramIncrement;
  bool vramIncrementOnHigh;
  // cgram access
  uint8_t cgramPointer;
  bool cgramSecondWrite;
  uint8_t cgramBuffer;
  // oam access
  uint16_t oamAdr;
  bool oamSecondWrite;
  uint8_t oamBuffer;

  // background layers
  BgLayer bgLayer[4];
  uint8_t scrollPrev;
  uint8_t scrollPrev2;
  
  // mode 7
  int16_t m7matrix[8]; // a, b, c, d, x, y, h, v
  uint8_t m7prev;
  bool m7largeField;
  bool m7charFill;
  bool m7xFlip;
  bool m7yFlip;
  bool m7extBg_always_zero;
  // mode 7 internal
  int32_t m7startX;
  int32_t m7startY;

  uint16_t oam[0x110];
  
  // store 31 extra entries to remove the need for clamp
  uint8_t brightnessMult[32 + 31];
  uint8_t brightnessMultHalf[32 * 2];
  uint16_t cgram[0x100];
  uint8_t mosaicModulo[kPpuXPixels];
  uint32_t colorMapRgb[256];
  PpuPixelPrioBufs bgBuffers[2];
  PpuPixelPrioBufs objBuffer;
  uint16_t vram[0x8000];
};

Ppu* ppu_init();
void ppu_free(Ppu* ppu);
void ppu_reset(Ppu* ppu);
void ppu_handleVblank(Ppu* ppu);
void ppu_runLine(Ppu* ppu, int line);
// Zoom out: draws a line above the SNES screen (|line| 0 or less; 1 is the first SNES line).
void ppu_runTopLine(Ppu* ppu, int line);
uint8_t ppu_read(Ppu* ppu, uint8_t adr);
void ppu_write(Ppu* ppu, uint8_t adr, uint8_t val);
void ppu_saveload(Ppu *ppu, SaveLoadFunc *func, void *ctx);
void PpuBeginDrawing(Ppu *ppu, uint8_t *buffer, size_t pitch, uint32_t render_flags);

// Returns the current render scale, 1x = 256px, 2x=512px, 4x=1024px
int PpuGetCurrentRenderScale(Ppu *ppu, uint32_t render_flags);

void PpuSetMode7PerspectiveCorrection(Ppu *ppu, int low, int high);
void PpuSetExtraSideSpace(Ppu *ppu, int left, int right, int top, int bottom);

#endif  // ZELDA3_SNES_PPU_H_
