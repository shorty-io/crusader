#include "debug.h"
#include "tiles.h"
#include <string.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include <hardware/custom.h>
#include "ilbmr.h"
#include "system.h"
#include "tile_damage_masks.h"
#include "rubble_images.h"
#include "castle.h"

extern struct Custom custom;

struct BitMap tiles;
static UBYTE *interleavedTiles = NULL;
static ULONG interleavedTilesSize = 0;

#define HEALTH_FULL_BLOCK MAX_TILE_HEALTH

TileDescription tileSet[] = { { 0, {0, 0, 0, 0}, 0}, // emptyTile
							  { 1, {0, 0, 16, 16}, HEALTH_FULL_BLOCK }, // Castle tile 1
							  { 6, {0, 0, 16, 16}, HEALTH_FULL_BLOCK }, // Castle tile 6
							  { 7, {0, 0, 16, 16}, HEALTH_FULL_BLOCK }, // Castle tile 7
							  { 11, {0, 0, 0, 0}, 0}, // Grass tile
							  { 21, {0, 0, 16, 16}, HEALTH_FULL_BLOCK}, // Castle pinnacle
							  { 22, {0, 0, 16, 16}, HEALTH_FULL_BLOCK }, // Castle pinnacle
							  { 23, {0, 0, 16, 16}, HEALTH_FULL_BLOCK }, // Castle pinnacle
							  { 24, {0, 0, 16, 16}, HEALTH_FULL_BLOCK },  // Castle pinnacle
							  { 17, {0, 0, 0, 0}, 0}, // Tree top
							  { 18, {0, 0, 0, 0}, 0}, // Tree bottom
							  { 19, {0, 0, 0, 0}, 0}, // Hedge

							  /* Damaged castle wall tiles (solid, same health) */
							  { TILESET_DAMAGED_RIGHT,        {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_LEFT,         {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_TOP,          {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_BOTTOM,       {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_TOP_RIGHT,    {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_TOP_LEFT,     {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_BOTTOM_RIGHT, {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_BOTTOM_LEFT,  {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_LEFT_RIGHT,   {0, 0, 16, 16}, HEALTH_FULL_BLOCK },
							  { TILESET_DAMAGED_TOP_BOTTOM,   {0, 0, 16, 16}, HEALTH_FULL_BLOCK },

							  /* Rubble tiles (passable, no collision) - Forest (50..53), Lava (54..57), Winter (32..35), Desert (36..39) */
							  { 50, {0, 0, 0, 0}, 0 },
							  { 51, {0, 0, 0, 0}, 0 },
							  { 52, {0, 0, 0, 0}, 0 },
							  { 53, {0, 0, 0, 0}, 0 },
							  { 54, {0, 0, 0, 0}, 0 },
							  { 55, {0, 0, 0, 0}, 0 },
							  { 56, {0, 0, 0, 0}, 0 },
							  { 57, {0, 0, 0, 0}, 0 },
							  { 32, {0, 0, 0, 0}, 0 },
							  { 33, {0, 0, 0, 0}, 0 },
							  { 34, {0, 0, 0, 0}, 0 },
							  { 35, {0, 0, 0, 0}, 0 },
							  { 36, {0, 0, 0, 0}, 0 },
							  { 37, {0, 0, 0, 0}, 0 },
							  { 38, {0, 0, 0, 0}, 0 },
							  { 39, {0, 0, 0, 0}, 0 },

							  /* 3D Mound Plateau & Prominent Slope Terrain tiles (passable, no collision) */
							  { TILESET_MOUND_PLAT_A,         {0, 0, 0, 0}, 0 },
							  { TILESET_MOUND_PLAT_B,         {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_SOUTH_1,        {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_SOUTH_2,        {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_SOUTH_3,        {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_NORTH_1,        {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_NORTH_2,        {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_EAST_1,         {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_EAST_2,         {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_WEST_1,         {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_WEST_2,         {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_CORNER_SE,      {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_CORNER_SW,      {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_CORNER_NE,      {0, 0, 0, 0}, 0 },
							  { TILESET_SLOPE_CORNER_NW,      {0, 0, 0, 0}, 0 }
};

/**
 * PAL 320x256 is 20 x 16 tiles.
 */
BYTE playFieldPAL[] = {
	 0, 0, 0, 6, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 7, 0, 0, 0,
	 0, 0, 0, 6, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 7, 0, 0, 0,
	 1, 1, 1, 1, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 1, 1, 1, 1,
	 1, 1, 1, 1, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 1, 1, 1, 1,
	11,22,11,22,11,22,11,11,11,11,11,11,11,11,22,11,22,11,22,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,21,11,21,11,21,11,11,11,11,11,11,11,11,21,11,21,11,21,11,
	 1, 1, 1, 1, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 1, 1, 1, 1,
	 1, 1, 1, 1, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 1, 1, 1, 1,
	 0, 0, 0, 6, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 7, 0, 0, 0,
	 0, 0, 0, 6, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 7, 0, 0, 0
};
/**
 * NTSC 320x200 is 20 x 13 tiles.
 */
BYTE playFieldNTSC[] = {
	 0, 0, 0, 6, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 7, 0, 0, 0,
	 0, 0, 0, 6, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 7, 0, 0, 0,
	 1, 1, 1, 1, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 1, 1, 1, 1,
	 1, 1, 1, 1, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 1, 1, 1, 1,
	11,22,11,22,11,22,11,11,11,11,11,11,11,11,22,11,22,11,22,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,
	11,21,11,21,11,21,11,11,11,11,11,11,11,11,21,11,21,11,21,11,
	 1, 1, 1, 1, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 1, 1, 1, 1,
	 1, 1, 1, 1, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 1, 1, 1, 1,
	 0, 0, 0, 6, 1, 1,24,11,11,11,11,11,11,23, 1, 1, 7, 0, 0, 0,
	 0, 0, 0, 6, 1, 7,11,11,11,11,11,11,11,11, 6, 1, 7, 0, 0, 0
};

int playFieldWidth = 0;
int playFieldHeight = 0;
Tile playFieldTiles[16][20];
struct BitMap landscapeBitMap = { 0 };
static int currentLandscapeBiome = -1;
static BOOL landscapeInChip = FALSE;
static BOOL inRestoreTilesArea = FALSE;

#define LANDSCAPE_PLANE_BYTES (40 * 256)
#define LANDSCAPE_INTERLEAVED_BYTES (200 * 256)

static UBYTE *landscapeInterleavedChip = NULL;

BOOL isLandscapeBlitterActive(void) {
	return (landscapeInterleavedChip != NULL) ? TRUE : FALSE;
}

BOOL loadLandscape(int biome) {
	if (biome == currentLandscapeBiome &&
	    (landscapeInterleavedChip != NULL || landscapeBitMap.Planes[0] != NULL)) {
		return TRUE;
	}
	char filename[40];
	switch (biome) {
		case 2:
			strcpy(filename, "assets/landscape_volcanic.lbm");
			break;
		case 3:
			strcpy(filename, "assets/landscape_mountain.lbm");
			break;
		case 4:
			strcpy(filename, "assets/landscape_desert.lbm");
			break;
		case 1:
		default:
			strcpy(filename, "assets/landscape_canyon.lbm");
			biome = 1;
			break;
	}

	/* Try fast interleaved Chip RAM landscape (51.2 KB) whenever >= 118 KB contiguous
	 * Chip RAM is available (keeps >= 66 KB Chip RAM free for music modules).
	 * This lets copyLandscapeRect() use a single hardware Blitter copy (~20x faster than CPU). */
	if (landscapeInterleavedChip == NULL && landscapeBitMap.Planes[0] == NULL &&
	    AvailMem(MEMF_CHIP | MEMF_LARGEST) >= 118000UL) {
		landscapeInterleavedChip = (UBYTE *)AllocMem(LANDSCAPE_INTERLEAVED_BYTES, MEMF_CHIP | MEMF_CLEAR);
	}

	if (landscapeInterleavedChip != NULL) {
		PLANEPTR tmpPlanes[5] = { NULL, NULL, NULL, NULL, NULL };
		BOOL tmpOk = TRUE;
		for (int p = 0; p < 5; p++) {
			tmpPlanes[p] = (PLANEPTR)AllocMem(LANDSCAPE_PLANE_BYTES, MEMF_FAST | MEMF_CLEAR);
			if (!tmpPlanes[p]) {
				tmpPlanes[p] = (PLANEPTR)AllocMem(LANDSCAPE_PLANE_BYTES, MEMF_PUBLIC | MEMF_CLEAR);
			}
			if (!tmpPlanes[p]) {
				tmpOk = FALSE;
				break;
			}
		}

		BitMapHeader info;
		if (tmpOk && loadImageIntoPlanes(filename, tmpPlanes, &info)) {
			/* Convert 5 planar buffers into single interleaved Chip RAM buffer */
			for (WORD y = 0; y < 256; y++) {
				UBYTE *dstRow = landscapeInterleavedChip + ((ULONG)y * 200UL);
				ULONG srcOff = (ULONG)y * 40UL;
				for (int p = 0; p < 5; p++) {
					CopyMem(tmpPlanes[p] + srcOff, dstRow + (p * 40), 40);
				}
			}
			for (int p = 0; p < 5; p++) {
				FreeMem(tmpPlanes[p], LANDSCAPE_PLANE_BYTES);
			}
			/* Point landscapeBitMap.Planes[0] non-NULL so existing availability checks succeed */
			InitBitMap(&landscapeBitMap, 5, 320, 256);
			landscapeBitMap.BytesPerRow = 200;
			for (int p = 0; p < 5; p++) {
				landscapeBitMap.Planes[p] = landscapeInterleavedChip + (p * 40);
			}
			landscapeInChip = TRUE;
			currentLandscapeBiome = biome;
			return TRUE;
		}

		for (int p = 0; p < 5; p++) {
			if (tmpPlanes[p]) FreeMem(tmpPlanes[p], LANDSCAPE_PLANE_BYTES);
		}
		FreeMem(landscapeInterleavedChip, LANDSCAPE_INTERLEAVED_BYTES);
		landscapeInterleavedChip = NULL;
	}

	if (landscapeBitMap.Planes[0] == NULL) {
		InitBitMap(&landscapeBitMap, 5, 320, 256);
		initBitMap(&landscapeBitMap);
		landscapeInChip = FALSE;

		/* Prefer Fast RAM so 51.2 KB of precious Chip RAM remains free for screen and audio DMA */
		BOOL allocatedInFast = TRUE;
		for (int p = 0; p < 5; p++) {
			landscapeBitMap.Planes[p] = (PLANEPTR)AllocMem(LANDSCAPE_PLANE_BYTES, MEMF_FAST | MEMF_CLEAR);
			if (!landscapeBitMap.Planes[p]) {
				allocatedInFast = FALSE;
				break;
			}
		}
		if (!allocatedInFast) {
			/* Fall back to PUBLIC/ANY memory */
			freeLandscape();
			allocatedInFast = TRUE;
			for (int p = 0; p < 5; p++) {
				landscapeBitMap.Planes[p] = (PLANEPTR)AllocMem(LANDSCAPE_PLANE_BYTES, MEMF_PUBLIC | MEMF_CLEAR);
				if (!landscapeBitMap.Planes[p]) {
					allocatedInFast = FALSE;
					break;
				}
			}
		}
		if (!allocatedInFast) {
			/* Final fallback: Chip RAM if Fast/Public memory is unavailable */
			freeLandscape();
			landscapeInChip = TRUE;
			for (int p = 0; p < 5; p++) {
				landscapeBitMap.Planes[p] = (PLANEPTR)AllocMem(LANDSCAPE_PLANE_BYTES, MEMF_CHIP | MEMF_CLEAR);
				if (!landscapeBitMap.Planes[p]) {
					dprintf("Unable to allocate memory for %s\n", filename);
					freeLandscape();
					landscapeInChip = FALSE;
					return FALSE;
				}
			}
		}
	}

	BitMapHeader info;
	if (!loadImageIntoPlanes(filename, landscapeBitMap.Planes, &info)) {
		dprintf("Unable to load landscape %s\n", filename);
		currentLandscapeBiome = -1;
		return FALSE;
	}

	currentLandscapeBiome = biome;
	return TRUE;
}

void freeLandscape() {
	if (landscapeInterleavedChip != NULL) {
		WaitBlit();
		FreeMem(landscapeInterleavedChip, LANDSCAPE_INTERLEAVED_BYTES);
		landscapeInterleavedChip = NULL;
		for (int p = 0; p < 5; p++) {
			landscapeBitMap.Planes[p] = NULL;
		}
		landscapeInChip = FALSE;
		currentLandscapeBiome = -1;
		return;
	}
	for (int p = 0; p < 5; p++) {
		if (landscapeBitMap.Planes[p] != NULL) {
			FreeMem(landscapeBitMap.Planes[p], LANDSCAPE_PLANE_BYTES);
			landscapeBitMap.Planes[p] = NULL;
		}
	}
	landscapeInChip = FALSE;
	currentLandscapeBiome = -1;
}

void copyLandscapeRect(WORD x, WORD y, WORD width, WORD height, struct RastPort *rp) {
	if (!rp || !rp->BitMap || !landscapeBitMap.Planes[0]) return;
	if (x < 0) { width += x; x = 0; }
	if (y < 0) { height += y; y = 0; }
	if (x + width > resolutionX) width = resolutionX - x;
	if (y + height > resolutionY) height = resolutionY - y;
	if (width <= 0 || height <= 0) return;

	WORD startWord = x >> 4;
	WORD endWord = (x + width + 15) >> 4;
	if (endWord > 20) endWord = 20;
	WORD numWords = endWord - startWord;
	if (numWords <= 0) return;

	WORD blitX = startWord << 4;
	WORD blitW = numWords << 4;

	/* Ultra-fast single-blit interleaved Chip RAM path (OCS/ECS safe <= 200 rows per blit) */
	if (landscapeInterleavedChip != NULL) {
		WORD remH = height;
		WORD curY = y;
		WORD mod = 40 - (numWords << 1);
		WORD byteOff = startWord << 1;
		while (remH > 0) {
			WORD stripH = (remH > 200) ? 200 : remH;
			ULONG offset = (ULONG)curY * 200UL + (ULONG)byteOff;
			WaitBlit();
			custom.bltcon0 = 0x09F0; /* A -> D straight copy */
			custom.bltcon1 = 0;
			custom.bltafwm = 0xFFFF;
			custom.bltalwm = 0xFFFF;
			custom.bltamod = mod;
			custom.bltdmod = mod;
			custom.bltapt  = (APTR)(landscapeInterleavedChip + offset);
			custom.bltdpt  = (APTR)((UBYTE *)rp->BitMap->Planes[0] + offset);
			custom.bltsize = (UWORD)(((stripH * 5) << 6) | numWords);
			curY += stripH;
			remH -= stripH;
		}
		return;
	}

	WaitBlit();
	/* Fast hardware Blitter path when landscape planes reside in Chip RAM */
	if (landscapeInChip) {
		BltBitMap(&landscapeBitMap, blitX, y, rp->BitMap, blitX, y, blitW, height, 0xC0, 0xFF, NULL);
		WaitBlit();
		return;
	}

	if (startWord == 0 && numWords == 20) {
		ULONG srcRowBytes = landscapeBitMap.BytesPerRow;
		ULONG dstRowBytes = rp->BitMap->BytesPerRow;
		for (WORD r = 0; r < height; r++) {
			ULONG srcOffset = (ULONG)(y + r) * srcRowBytes;
			ULONG dstOffset = (ULONG)(y + r) * dstRowBytes;
			for (int p = 0; p < 5; p++) {
				if (landscapeBitMap.Planes[p] && rp->BitMap->Planes[p]) {
					CopyMem(landscapeBitMap.Planes[p] + srcOffset, rp->BitMap->Planes[p] + dstOffset, 40);
				}
			}
		}
	} else {
		WORD srcWordsPerRow = landscapeBitMap.BytesPerRow >> 1;
		WORD dstWordsPerRow = rp->BitMap->BytesPerRow >> 1;
		for (int p = 0; p < 5; p++) {
			if (!landscapeBitMap.Planes[p] || !rp->BitMap->Planes[p]) continue;
			UWORD *srcRow = ((UWORD *)landscapeBitMap.Planes[p]) + (y * srcWordsPerRow) + startWord;
			UWORD *dstRow = ((UWORD *)rp->BitMap->Planes[p]) + (y * dstWordsPerRow) + startWord;

			switch (numWords) {
			case 1:
				for (WORD r = 0; r < height; r++) {
					*dstRow = *srcRow;
					srcRow += srcWordsPerRow;
					dstRow += dstWordsPerRow;
				}
				break;
			case 2:
				for (WORD r = 0; r < height; r++) {
					*(ULONG *)dstRow = *(const ULONG *)srcRow;
					srcRow += srcWordsPerRow;
					dstRow += dstWordsPerRow;
				}
				break;
			case 3:
				for (WORD r = 0; r < height; r++) {
					*(ULONG *)dstRow = *(const ULONG *)srcRow;
					dstRow[2] = srcRow[2];
					srcRow += srcWordsPerRow;
					dstRow += dstWordsPerRow;
				}
				break;
			case 4:
				for (WORD r = 0; r < height; r++) {
					((ULONG *)dstRow)[0] = ((const ULONG *)srcRow)[0];
					((ULONG *)dstRow)[1] = ((const ULONG *)srcRow)[1];
					srcRow += srcWordsPerRow;
					dstRow += dstWordsPerRow;
				}
				break;
			default:
				for (WORD r = 0; r < height; r++) {
					for (WORD w = 0; w < numWords; w++) {
						dstRow[w] = srcRow[w];
					}
					srcRow += srcWordsPerRow;
					dstRow += dstWordsPerRow;
				}
				break;
			}
		}
	}
}

BOOL initTiles() {
	BitMapHeader infoHeader = loadImage("assets/tiles.lbm", &tiles);
	if(infoHeader.width == 0 && infoHeader.height == 0) {
		dprintf("Unable to read assets/tiles.lbm\n");
		return FALSE;
	}

	/* Convert planar tiles to interleaved layout in Chip RAM for fast 1-pass hardware blits */
	interleavedTilesSize = (ULONG)infoHeader.height * 5 * (infoHeader.width / 8);
	interleavedTiles = (UBYTE *)AllocMem(interleavedTilesSize, MEMF_CHIP | MEMF_CLEAR);
	if (interleavedTiles) {
		WORD bytesPerLine = infoHeader.width / 8; // 40
		for (WORD y = 0; y < infoHeader.height; y++) {
			for (WORD p = 0; p < 5; p++) {
				if (tiles.Planes[p]) {
					CopyMem(tiles.Planes[p] + (y * bytesPerLine),
					        interleavedTiles + ((y * 5 + p) * bytesPerLine),
					        bytesPerLine);
				}
			}
		}
		/* Free planar tiles immediately: interleavedTiles in Chip RAM is now the sole blit source */
		freeBitMap(&tiles);
	}

	return TRUE;
}

void closeTiles() {
	if (interleavedTiles) {
		FreeMem(interleavedTiles, interleavedTilesSize);
		interleavedTiles = NULL;
		interleavedTilesSize = 0;
	}
	freeBitMap(&tiles);
	freeLandscape();
}

TileDescription *getTileDescription(int tileNumber) {
	for(int t=0;t<sizeof(tileSet) / sizeof(TileDescription);t++) {
		if(tileSet[t].tileNumber == tileNumber) {
			return &tileSet[t];
		}
	}
	return NULL;
}

void drawTile(Tile *tile) {
	drawTileTo(tile, hiddenRastPorts[0]);
	drawTileTo(tile, hiddenRastPorts[1]);
}

static inline BOOL isCastleWallTile(int tileNumber) {
	return (tileNumber == 1 || (tileNumber >= 40 && tileNumber <= 49));
}

static inline BOOL isRubbleTile(int tileNumber) {
	return ((tileNumber >= TILESET_RUBBLE_BASE && tileNumber < (TILESET_RUBBLE_BASE + NUM_RUBBLE_TILES)) ||
	        (tileNumber >= TILESET_RUBBLE_LAVA_BASE && tileNumber < (TILESET_RUBBLE_LAVA_BASE + NUM_RUBBLE_TILES)) ||
	        (tileNumber >= TILESET_RUBBLE_WINTER_BASE && tileNumber < (TILESET_RUBBLE_WINTER_BASE + NUM_RUBBLE_TILES)) ||
	        (tileNumber >= TILESET_RUBBLE_DESERT_BASE && tileNumber < (TILESET_RUBBLE_DESERT_BASE + NUM_RUBBLE_TILES)));
}

/* Eroded margin bitmasks for damaged castle wall tiles 40..49 so chipped edges blend into any biome's landscapeBitMap */
static const UWORD damagedEdgeErodedMask[10][16] = {
	{ 0x001f, 0x007f, 0x000f, 0x003f, 0x007f, 0x000f, 0x003f, 0x0007, 0x01ff, 0x003f, 0x0007, 0x001f, 0x003f, 0x00ff, 0x001f, 0x0003 },
	{ 0xf000, 0xc000, 0xf000, 0xfc00, 0xf000, 0xc000, 0xf000, 0xfc00, 0xf000, 0xc000, 0xf000, 0xfc00, 0xf000, 0xc000, 0xf000, 0xfc00 },
	{ 0xffff, 0xffff, 0xbbbb, 0xbbbb, 0x1111, 0x1111, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
	{ 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0080, 0x0084, 0x4884, 0x5acc, 0xdade, 0xfede, 0xfffe, 0xffff, 0xffff },
	{ 0x3fff, 0x1fff, 0x0fff, 0x07ff, 0x03ff, 0x01ff, 0x00ff, 0x007f, 0x003f, 0x001f, 0x000f, 0x0007, 0x0003, 0x0001, 0x0000, 0x0000 },
	{ 0xfffc, 0xfff8, 0xfff0, 0xffe0, 0xffc0, 0xff80, 0xff00, 0xfe00, 0xfc00, 0xf800, 0xf000, 0xe000, 0xc000, 0x8000, 0x0000, 0x0000 },
	{ 0x0000, 0x0000, 0x0001, 0x0003, 0x0007, 0x000f, 0x001f, 0x003f, 0x007f, 0x00ff, 0x01ff, 0x03ff, 0x07ff, 0x0fff, 0x1fff, 0x3fff },
	{ 0x0000, 0x0000, 0x8000, 0xc000, 0xe000, 0xf000, 0xf800, 0xfc00, 0xfe00, 0xff00, 0xff80, 0xffc0, 0xffe0, 0xfff0, 0xfff8, 0xfffc },
	{ 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f, 0xf00f },
	{ 0xffff, 0xffff, 0xffff, 0xffff, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xffff, 0xffff, 0xffff, 0xffff },
};

static void applyDamagedWallEdgeBlend(Tile *tile, struct RastPort *rp) {
	if (!tile || !rp || !rp->BitMap || !landscapeBitMap.Planes[0]) return;
	int tNum = tile->description.tileNumber;
	if (tNum < 40 || tNum > 49) return;
	if (tile->x < 0 || tile->x + 16 > resolutionX) return;

	int idx = tNum - 40;
	UWORD bytesPerRow = rp->BitMap->BytesPerRow;
	WORD tileXByte = tile->x >> 3;

	for (int line = 0; line < 16; line++) {
		if (tile->y + line < 0 || tile->y + line >= resolutionY) continue;
		UWORD eroded = damagedEdgeErodedMask[idx][line];
		if (eroded == 0) continue;
		UWORD keep = ~eroded;
		int lineByteOffset = (tile->y + line) * bytesPerRow + tileXByte;
		int bgByteOffset = (tile->y + line) * landscapeBitMap.BytesPerRow + tileXByte;
		for (int p = 0; p < 5; p++) {
			if (!rp->BitMap->Planes[p] || !landscapeBitMap.Planes[p]) continue;
			UWORD *destPtr = (UWORD *)(rp->BitMap->Planes[p] + lineByteOffset);
			UWORD bgWord = *(UWORD *)(landscapeBitMap.Planes[p] + bgByteOffset);
			*destPtr = (*destPtr & keep) | (bgWord & eroded);
		}
	}
}

/**
 * Applies directional degradation masks to a damaged tile in the destination RastPort bitmap.
 * Replaces eroded stone with background landscape and applies crack lines.
 */
static void applyTileDamage(Tile *tile, struct RastPort *rp) {
	if (!tile || !rp || !rp->BitMap) return;
	if (tile->x < 0 || tile->x + 16 > resolutionX) return;

	int stage = MAX_TILE_HEALTH - tile->health;
	if (stage < 1) stage = 1;
	if (stage > 20) stage = 20;

	UBYTE dir = tile->damageDir;
	if (dir > 3) dir = 0;

	UWORD bytesPerRow = rp->BitMap->BytesPerRow;
	WORD tileXByte = tile->x >> 3;

	for (int line = 0; line < 16; line++) {
		if (tile->y + line < 0 || tile->y + line >= resolutionY) continue;

		UWORD eroded = damageErodedMask[dir][stage][line];
		UWORD crack  = damageCrackMask[dir][stage][line] & ~eroded;
		UWORD keep   = ~(eroded | crack);

		if ((eroded | crack) == 0) continue;

		int lineByteOffset = (tile->y + line) * bytesPerRow + tileXByte;
		int bgByteOffset = (tile->y + line) * landscapeBitMap.BytesPerRow + tileXByte;

		for (int p = 0; p < 5; p++) {
			if (!rp->BitMap->Planes[p]) continue;
			UWORD *destPtr = (UWORD *)(rp->BitMap->Planes[p] + lineByteOffset);
			UWORD srcWord = *destPtr;
			UWORD foundationWord = landscapeBitMap.Planes[p]
				? *(UWORD *)(landscapeBitMap.Planes[p] + bgByteOffset)
				: foundationTilePlanes[p][line];
			UWORD crackWord = (p == 2) ? crack : 0;

			*destPtr = (srcWord & keep) | (foundationWord & eroded) | crackWord;
		}
	}
}

/**
 * Renders an isolated tile directly onto a designated target RastPort surface.
 * Safely guards the Blitter registers from being overrun by waiting for readiness.
 * Applies progressive damage degradation when the tile has sustained damage.
 */
void drawTileTo(Tile *tile, struct RastPort *rp) {
	// CRITICAL FIX: Always wait for the Blitter to finish its prior operation 
	// before modifying source/destination pointers or fire registers!
	WaitBlit();

	/* Tile 0 is the inner sanctum - preserved as custom wood/burned floor */
	if (tile->description.tileNumber == 0) {
		return;
	}

	/* Tile 11 is open landscape pass-through */
	if (tile->description.tileNumber == 11) {
		if (landscapeBitMap.Planes[0]) {
			copyLandscapeRect(tile->x, tile->y, 16, 16, rp);
		}
		return;
	}

	/* Render rubble as a transparent masked stone overlay directly over the painted landscape */
	if (isRubbleTile(tile->description.tileNumber)) {
		if (!inRestoreTilesArea && landscapeBitMap.Planes[0]) {
			copyLandscapeRect(tile->x, tile->y, 16, 16, rp);
		}
		int tNum = tile->description.tileNumber;
		int variant = 0;
		if (tNum >= TILESET_RUBBLE_LAVA_BASE && tNum < TILESET_RUBBLE_LAVA_BASE + NUM_RUBBLE_TILES) {
			variant = tNum - TILESET_RUBBLE_LAVA_BASE;
		} else if (tNum >= TILESET_RUBBLE_WINTER_BASE && tNum < TILESET_RUBBLE_WINTER_BASE + NUM_RUBBLE_TILES) {
			variant = tNum - TILESET_RUBBLE_WINTER_BASE;
		} else if (tNum >= TILESET_RUBBLE_DESERT_BASE && tNum < TILESET_RUBBLE_DESERT_BASE + NUM_RUBBLE_TILES) {
			variant = tNum - TILESET_RUBBLE_DESERT_BASE;
		} else {
			variant = tNum - TILESET_RUBBLE_BASE;
		}
		drawRubbleOverlay(variant, tile->x, tile->y, rp);
		return;
	}

	WORD srcX, srcY;
	if(tile->description.tileNumber < 20) {
		srcX = tile->description.tileNumber * 16;
		srcY = 0;
	} else if(tile->description.tileNumber < 40) {
		srcX = (tile->description.tileNumber - 20) * 16;
		srcY = 16;
	} else {
		srcX = (tile->description.tileNumber - 40) * 16;
		srcY = 32;
	}

	if (interleavedTiles) {
		APTR srcAddr  = (APTR)(interleavedTiles + (srcY * 5 * 40) + (srcX >> 3));
		APTR destAddr = (APTR)(((UBYTE *)rp->BitMap->Planes[0]) + (tile->y * 200) + (tile->x >> 3));

		custom.bltcon0 = 0x09F0; // A -> D copy
		custom.bltcon1 = 0;
		custom.bltafwm = 0xFFFF;
		custom.bltalwm = 0xFFFF;
		custom.bltamod = 38;
		custom.bltdmod = 38;
		custom.bltapt  = srcAddr;
		custom.bltdpt  = destAddr;
		custom.bltsize = (80 << 6) | 1;
	} else {
		BltBitMapRastPort(&tiles, srcX, srcY, rp, tile->x, tile->y, 16, 16, 0xc0);
	}

	if (tile->description.tileNumber >= 40 && tile->description.tileNumber <= 49) {
		WaitBlit();
		applyDamagedWallEdgeBlend(tile, rp);
	}

	if(tile->health < MAX_TILE_HEALTH && tile->health > 0) {
		WaitBlit();
		applyTileDamage(tile, rp);
	}
}

/**
 * High-performance frame refresh: Re-draws the entire clean playfield tile structure
 * directly onto the unseen double-buffer frame work surface without register overruns.
 */
void refreshPlayfieldTiles(struct RastPort *rp) {
	int columns = resolutionX / 16;
	int rows = resolutionY / 16;

	// Only draw non-grass, non-sanctum tiles over the already-blitted landscape
	for(int y = 0; y < rows; y++) {
		for(int x = 0; x < columns; x++) {
			if (playFieldTiles[y][x].description.tileNumber != 11 &&
			    playFieldTiles[y][x].description.tileNumber != 0) {
				drawTileTo(&playFieldTiles[y][x], rp);
			}
		}
	}
	
	// Final safety synchronization check before passing the frame to the copper/display flip
	WaitBlit(); 
}


void drawTiles(struct RastPort *rp) {
	int numberOfTiles = 0;
	playFieldWidth = resolutionX / 16;
	playFieldHeight = 0;
	for(int y=0;y<resolutionY / 16;y++) {
		playFieldHeight++;
		for(int x=0;x<resolutionX / 16;x++) {
			for(int t=0;t<sizeof(tileSet) / sizeof(TileDescription);t++) {
				if(isPAL()) {
					if(tileSet[t].tileNumber == playFieldPAL[numberOfTiles]) {
						playFieldTiles[y][x].description = tileSet[t];
						playFieldTiles[y][x].x = x * 16;
						playFieldTiles[y][x].y = y * 16;
						playFieldTiles[y][x].baseTileNumber = tileSet[t].tileNumber;
						playFieldTiles[y][x].damageDir = DAMAGE_DIR_BOTTOM;
						if(playFieldTiles[y][x].description.collisionArea.maxX > 0 ||
						   playFieldTiles[y][x].description.collisionArea.maxY > 0) {
							playFieldTiles[y][x].description.collisionArea.minX += playFieldTiles[y][x].x;
							playFieldTiles[y][x].description.collisionArea.maxX += playFieldTiles[y][x].x;
							playFieldTiles[y][x].description.collisionArea.minY += playFieldTiles[y][x].y;
							playFieldTiles[y][x].description.collisionArea.maxY += playFieldTiles[y][x].y;
							playFieldTiles[y][x].health = tileSet[t].initialHealth;
						} else {
							playFieldTiles[y][x].health = 0;
						}
						break;
					}
				} else {
					if(tileSet[t].tileNumber == playFieldNTSC[numberOfTiles]) {
						playFieldTiles[y][x].description = tileSet[t];
						playFieldTiles[y][x].x = x * 16;
						playFieldTiles[y][x].y = y * 16;
						playFieldTiles[y][x].baseTileNumber = tileSet[t].tileNumber;
						playFieldTiles[y][x].damageDir = DAMAGE_DIR_BOTTOM;
						if(playFieldTiles[y][x].description.collisionArea.maxX > 0 ||
						   playFieldTiles[y][x].description.collisionArea.maxY > 0) {
							playFieldTiles[y][x].description.collisionArea.minX += playFieldTiles[y][x].x;
							playFieldTiles[y][x].description.collisionArea.maxX += playFieldTiles[y][x].x;
							playFieldTiles[y][x].description.collisionArea.minY += playFieldTiles[y][x].y;
							playFieldTiles[y][x].description.collisionArea.maxY += playFieldTiles[y][x].y;
							playFieldTiles[y][x].health = tileSet[t].initialHealth;
						} else {
							playFieldTiles[y][x].health = 0;
						}
						break;
					}
				}
			}
			if (playFieldTiles[y][x].description.tileNumber != 11 &&
			    playFieldTiles[y][x].description.tileNumber != 0) {
				drawTileTo(&playFieldTiles[y][x], rp);
			}
			numberOfTiles++;
		}
	}
	WaitBlit();
}

Tile *checkCollision(Box *collisionObject) {
	int maxCols = resolutionX / 16;
	int maxRows = resolutionY / 16;

	int leftTile = collisionObject->minX / 16;
	int rightTile = collisionObject->maxX / 16;
	int topTile = collisionObject->minY / 16;
	int bottomTile = collisionObject->maxY / 16;

	if(leftTile < 0) leftTile = 0;
	if(rightTile >= maxCols) rightTile = maxCols - 1;
	if(topTile < 0) topTile = 0;
	if(bottomTile >= maxRows) bottomTile = maxRows - 1;

	for(int x = leftTile; x <= rightTile; x++) {
		for(int y = topTile; y <= bottomTile; y++) {
			if((collisionObject->minX < playFieldTiles[y][x].description.collisionArea.maxX) &&
			   (collisionObject->maxX > playFieldTiles[y][x].description.collisionArea.minX) &&
			   (collisionObject->minY < playFieldTiles[y][x].description.collisionArea.maxY) &&
			   (collisionObject->maxY > playFieldTiles[y][x].description.collisionArea.minY)) {
				return &playFieldTiles[y][x];
			}
		}
	}
	return NULL;
}

static int getDamagedTileNumber(UBYTE mask) {
	switch(mask) {
		case DAMAGE_EDGE_RIGHT:
			return TILESET_DAMAGED_RIGHT;
		case DAMAGE_EDGE_LEFT:
			return TILESET_DAMAGED_LEFT;
		case DAMAGE_EDGE_TOP:
			return TILESET_DAMAGED_TOP;
		case DAMAGE_EDGE_BOTTOM:
			return TILESET_DAMAGED_BOTTOM;
		case (DAMAGE_EDGE_TOP | DAMAGE_EDGE_RIGHT):
			return TILESET_DAMAGED_TOP_RIGHT;
		case (DAMAGE_EDGE_TOP | DAMAGE_EDGE_LEFT):
			return TILESET_DAMAGED_TOP_LEFT;
		case (DAMAGE_EDGE_BOTTOM | DAMAGE_EDGE_RIGHT):
			return TILESET_DAMAGED_BOTTOM_RIGHT;
		case (DAMAGE_EDGE_BOTTOM | DAMAGE_EDGE_LEFT):
			return TILESET_DAMAGED_BOTTOM_LEFT;
		case (DAMAGE_EDGE_LEFT | DAMAGE_EDGE_RIGHT):
			return TILESET_DAMAGED_LEFT_RIGHT;
		case (DAMAGE_EDGE_TOP | DAMAGE_EDGE_BOTTOM):
			return TILESET_DAMAGED_TOP_BOTTOM;
		default:
			/* 3 or 4 damaged sides, or single side fallback */
			if((mask & DAMAGE_EDGE_TOP) && (mask & DAMAGE_EDGE_RIGHT))
				return TILESET_DAMAGED_TOP_RIGHT;
			if((mask & DAMAGE_EDGE_TOP) && (mask & DAMAGE_EDGE_LEFT))
				return TILESET_DAMAGED_TOP_LEFT;
			if((mask & DAMAGE_EDGE_BOTTOM) && (mask & DAMAGE_EDGE_RIGHT))
				return TILESET_DAMAGED_BOTTOM_RIGHT;
			if((mask & DAMAGE_EDGE_BOTTOM) && (mask & DAMAGE_EDGE_LEFT))
				return TILESET_DAMAGED_BOTTOM_LEFT;
			if(mask & DAMAGE_EDGE_RIGHT)
				return TILESET_DAMAGED_RIGHT;
			if(mask & DAMAGE_EDGE_LEFT)
				return TILESET_DAMAGED_LEFT;
			if(mask & DAMAGE_EDGE_TOP)
				return TILESET_DAMAGED_TOP;
			if(mask & DAMAGE_EDGE_BOTTOM)
				return TILESET_DAMAGED_BOTTOM;
			return 1;
	}
}

/**
 * Checks neighboring tiles for rubble and updates this castle wall tile
 * to the corresponding damaged-edge graphic variant.
 */
void updateAdjacentTileDamage(int col, int row) {
	int maxCols = resolutionX / 16;
	int maxRows = resolutionY / 16;

	if(col < 0 || col >= maxCols || row < 0 || row >= maxRows) {
		return;
	}

	Tile *t = &playFieldTiles[row][col];
	if(!isCastleWallTile(t->description.tileNumber)) {
		return;
	}

	UBYTE mask = 0;
	if(col + 1 < maxCols && isRubbleTile(playFieldTiles[row][col + 1].description.tileNumber)) {
		mask |= DAMAGE_EDGE_RIGHT;
	}
	if(col - 1 >= 0 && isRubbleTile(playFieldTiles[row][col - 1].description.tileNumber)) {
		mask |= DAMAGE_EDGE_LEFT;
	}
	if(row - 1 >= 0 && isRubbleTile(playFieldTiles[row - 1][col].description.tileNumber)) {
		mask |= DAMAGE_EDGE_TOP;
	}
	if(row + 1 < maxRows && isRubbleTile(playFieldTiles[row + 1][col].description.tileNumber)) {
		mask |= DAMAGE_EDGE_BOTTOM;
	}

	int newTileNum = (mask != 0) ? getDamagedTileNumber(mask) : 1;
	if(newTileNum != t->description.tileNumber) {
		TileDescription *desc = getTileDescription(newTileNum);
		if(desc != NULL) {
			t->description.tileNumber = desc->tileNumber;
			drawTile(t);
		}
	}
}

/**
 * Replaces a destroyed castle tile with a rubble tile (passable, no collision),
 * and triggers damaged edge updates on all adjacent surviving castle wall blocks.
 */
int getRubbleBaseTile() {
	if (currentLandscapeBiome == 2) {
		return TILESET_RUBBLE_LAVA_BASE;
	} else if (currentLandscapeBiome == 3) {
		return TILESET_RUBBLE_WINTER_BASE;
	} else if (currentLandscapeBiome == 4) {
		return TILESET_RUBBLE_DESERT_BASE;
	}
	return TILESET_RUBBLE_BASE;
}

void destroyTile(Tile *tile) {
	if (!tile) return;
	int col = tile->x / 16;
	int row = tile->y / 16;
	int maxCols = resolutionX / 16;
	int maxRows = resolutionY / 16;

	if (col < 0 || col >= maxCols || row < 0 || row >= maxRows) return;

	/* Pick deterministic biome-matched rubble variant based on currentLandscapeBiome and tile position */
	int rubbleBase = getRubbleBaseTile();
	int rubbleTileNum = rubbleBase + ((col + row * 3) % NUM_RUBBLE_TILES);
	TileDescription *tileDescription = getTileDescription(rubbleTileNum);

	if(tileDescription != NULL) {
		tile->description = *tileDescription;
	} else {
		tile->description.tileNumber = rubbleTileNum;
	}

	/* Disable collision so balls pass freely through the rubble */
	tile->description.collisionArea.minX = 0;
	tile->description.collisionArea.maxX = 0;
	tile->description.collisionArea.minY = 0;
	tile->description.collisionArea.maxY = 0;
	tile->health = 0;

	/* Redraw rubble tile on both hidden RastPorts */
	drawTile(tile);

	/* Structural integrity: if this destroyed wall tile was supporting a merlon/pinnacle,
	 * the unsupported merlon loses its foundation and collapses into rubble immediately */
	if (row > 0 && playFieldTiles[row - 1][col].description.tileNumber == 21 && playFieldTiles[row - 1][col].health > 0) {
		/* Lower castle horizontal merlon (tile 21) sitting above row 12 */
		destroyTile(&playFieldTiles[row - 1][col]);
	}
	if (row + 1 < maxRows && playFieldTiles[row + 1][col].description.tileNumber == 22 && playFieldTiles[row + 1][col].health > 0) {
		/* Upper castle horizontal merlon (tile 22) sitting below row 3 */
		destroyTile(&playFieldTiles[row + 1][col]);
	}
	if (col > 0 && playFieldTiles[row][col - 1].description.tileNumber == 23 && playFieldTiles[row][col - 1].health > 0) {
		/* Right castle vertical pinnacle (tile 23) sitting to the left of col 14 */
		destroyTile(&playFieldTiles[row][col - 1]);
	}
	if (col + 1 < maxCols && playFieldTiles[row][col + 1].description.tileNumber == 24 && playFieldTiles[row][col + 1].health > 0) {
		/* Left castle vertical pinnacle (tile 24) sitting to the right of col 5 */
		destroyTile(&playFieldTiles[row][col + 1]);
	}

	/* Update all 4 orthogonal neighboring castle blocks with damaged edges */
	updateAdjacentTileDamage(col + 1, row);
	updateAdjacentTileDamage(col - 1, row);
	updateAdjacentTileDamage(col, row - 1);
	updateAdjacentTileDamage(col, row + 1);
}

/**
 * Inflicts damage on a tile from a specific direction.
 * If health reaches zero or below, the tile is destroyed and turned into rubble.
 * Otherwise, redraws the tile with its new visual degradation state.
 */
void damageTile(Tile *tile, int damageAmount, UBYTE direction) {
	if (!tile || tile->health <= 0) return;

	tile->damageDir = direction;
	tile->health -= damageAmount;
	if (tile->health <= 0) {
		tile->health = 0;
		destroyTile(tile);
	} else {
		drawTile(tile);
	}
}

/**
 * Restores all background tiles overlapping a given bounding box.
 * This guarantees 100% clean background restoration for any BOBs,
 * even when BOBs cross each other or when tiles change underneath.
 */
void restoreTilesArea(WORD x, WORD y, WORD width, WORD height, struct RastPort *rp) {
	if (!rp || width <= 0 || height <= 0) return;

	WORD maxCols = resolutionX / 16;
	WORD maxRows = resolutionY / 16;

	if (x + width <= 0 || x >= resolutionX || y + height <= 0 || y >= resolutionY) {
		return;
	}

	WORD startCol = (x < 0) ? 0 : (x / 16);
	WORD endCol   = (x + width - 1) / 16;
	WORD startRow = (y < 0) ? 0 : (y / 16);
	WORD endRow   = (y + height - 1) / 16;

	if (startCol >= maxCols || startRow >= maxRows) return;
	if (endCol >= maxCols) endCol = maxCols - 1;
	if (endRow >= maxRows) endRow = maxRows - 1;

	WORD blitX = startCol * 16;
	WORD blitY = startRow * 16;
	WORD blitW = (endCol - startCol + 1) * 16;
	WORD blitH = (endRow - startRow + 1) * 16;

	/* Fast corridor path: in central horizontal corridor (rows 5..10), all tiles are flat grass (tile 11).
	 * Copy only the exact requested scanline range [y..y+height) instead of expanding to full 16px tile rows! */
	if (startRow >= 5 && endRow <= 10 && landscapeBitMap.Planes[0] != NULL) {
		WORD cy = (y < 0) ? 0 : y;
		WORD ch = height - (cy - y);
		if (cy + ch > resolutionY) ch = resolutionY - cy;
		if (ch > 0) {
			copyLandscapeRect(blitX, cy, blitW, ch, rp);
		}
		return;
	}

	/* 1. Fast word-aligned restore of pristine continuous painted backdrop slice */
	if (landscapeBitMap.Planes[0] != NULL) {
		copyLandscapeRect(blitX, blitY, blitW, blitH, rp);
	}

	/* 2. Corridor check: in central horizontal corridor, all tiles are tile 11 (grass).
	 * Skip tile loop and sanctum checks entirely! */
	if (startRow >= 5 && endRow <= 10) {
		return;
	}

	/* 3. Redraw any damaged/surviving castle bricks or rubble that overlap this area */
	BOOL drewBricks = FALSE;
	inRestoreTilesArea = TRUE;
	for (WORD r = startRow; r <= endRow; r++) {
		for (WORD c = startCol; c <= endCol; c++) {
			int tNum = playFieldTiles[r][c].description.tileNumber;
			if ((tNum != 11 || landscapeBitMap.Planes[0] == NULL) && tNum != 0) {
				drawTileTo(&playFieldTiles[r][c], rp);
				drewBricks = TRUE;
			}
		}
	}
	inRestoreTilesArea = FALSE;
	if (drewBricks) {
		WaitBlit();
	}

	/* 4. Restore inner sanctum floor, helmet, and bomb counter */
	if (startCol <= 2 && startRow <= 1) {
		restoreSanctumFloor(CASTLE_UPPER_LEFT, rp);
	}
	if (endCol >= maxCols - 3 && startRow <= 1) {
		restoreSanctumFloor(CASTLE_UPPER_RIGHT, rp);
	}
	if (startCol <= 2 && endRow >= maxRows - 2) {
		restoreSanctumFloor(CASTLE_LOWER_LEFT, rp);
	}
	if (endCol >= maxCols - 3 && endRow >= maxRows - 2) {
		restoreSanctumFloor(CASTLE_LOWER_RIGHT, rp);
	}
}

/**
 * Restores a deduplicated set of 16x16 tiles specified by a per-row 20-bit bitmask.
 * Batches contiguous horizontal tile runs for fast landscape restoration and ensures
 * each brick, rubble tile, and inner sanctum is restored at most once per frame.
 */
void restoreDirtyTileMask(const ULONG *tileMask, struct RastPort *rp) {
	if (!tileMask || !rp) return;

	WORD maxCols = resolutionX >> 4;
	WORD maxRows = resolutionY >> 4;
	BOOL hasLandscape = (landscapeBitMap.Planes[0] != NULL);
	BOOL drewBricks = FALSE;
	UBYTE sanctumFlags = 0;

	inRestoreTilesArea = TRUE;
	for (WORD r = 0; r < maxRows; r++) {
		ULONG rowBits = tileMask[r];
		if (rowBits == 0) continue;

		/* 1. Restore pristine landscape across contiguous horizontal runs */
		if (hasLandscape) {
			WORD c = 0;
			while (c < maxCols) {
				if (!(rowBits & (1UL << c))) {
					c++;
					continue;
				}
				WORD runStart = c;
				while (c < maxCols && (rowBits & (1UL << c))) {
					c++;
				}
				copyLandscapeRect((WORD)(runStart << 4), (WORD)(r << 4),
				                  (WORD)((c - runStart) << 4), 16, rp);
			}
		}

		/* 2. Central horizontal corridor rows 5..10 only contain tile 11 (grass) */
		if (r >= 5 && r <= 10) {
			continue;
		}

		/* 3. Redraw any non-grass, non-sanctum tiles and record sanctum overlap */
		for (WORD c = 0; c < maxCols; c++) {
			if (!(rowBits & (1UL << c))) continue;
			int tNum = playFieldTiles[r][c].description.tileNumber;
			if ((tNum != 11 || !hasLandscape) && tNum != 0) {
				drawTileTo(&playFieldTiles[r][c], rp);
				drewBricks = TRUE;
			}
			if (r <= 1) {
				if (c <= 2) sanctumFlags |= (1 << CASTLE_UPPER_LEFT);
				else if (c >= maxCols - 3) sanctumFlags |= (1 << CASTLE_UPPER_RIGHT);
			} else if (r >= maxRows - 2) {
				if (c <= 2) sanctumFlags |= (1 << CASTLE_LOWER_LEFT);
				else if (c >= maxCols - 3) sanctumFlags |= (1 << CASTLE_LOWER_RIGHT);
			}
		}
	}
	inRestoreTilesArea = FALSE;

	if (drewBricks) {
		WaitBlit();
	}

	if (sanctumFlags) {
		for (short s = 0; s < 4; s++) {
			if (sanctumFlags & (1 << s)) {
				restoreSanctumFloor(s, rp);
			}
		}
	}
}



