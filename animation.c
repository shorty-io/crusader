#include "animation.h"
#include <proto/exec.h>
#include <exec/memory.h>
#include <proto/graphics.h>
#include <clib/exec_protos.h>
#include <proto/dos.h>
#include <hardware/custom.h>
#include "system.h"
#include "bob.h"
#include "tiles.h"
#include "debug.h"
#include "sfx.h"
#include "castle.h"
#include "copper.h"
#include "sprite.h"
#include "explosion_images.h"

extern struct Custom custom;
extern USHORT initcolortable[];

/* ========================================================================= */
/* VARIANT B: SHOCKWAVE SHATTER — MULTI-BOB + RING + FULL-PALETTE FLASH     */
/* ========================================================================= */

#define EXPL_TICKS_PER_FRAME 2
#define MAX_SHOCKWAVES       2
#define MAX_SW_PIXELS        1024

struct ExplosionSlot {
	struct NativeBob *bob;
	UBYTE *chipImage;
	BOOL active;
	short animIndex;
	short frameCounter;
	short loadedFrame;
};

struct ShockwaveRing {
	BOOL active;
	WORD cx, cy;
	BYTE dirX, dirY;
	WORD radius;
	WORD speed;
	WORD thickness;
	short age;
	short life;
	BOOL isSecondary;
};

static struct ExplosionSlot explSlots[MAX_ACTIVE_EXPLOSIONS];
static struct ShockwaveRing shockwaves[MAX_SHOCKWAVES];

/* Precomputed row byte offsets for zero-multiply interleaved & landscape indexing */
static UWORD rowOffScreen[256];
static UWORD rowOffBg[256];
static const UBYTE bitMaskTab[8] = { 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01 };

/* Per-buffer exact 5-plane byte-level save/restore list for shockwave pixels
 * (eliminates expensive full 16x16 tile Blitter redraws over bricks/rubble) */
static UWORD swPixDstOff[2][MAX_SW_PIXELS];
static UBYTE swPixSaved[2][MAX_SW_PIXELS][5];
static UWORD swPixTileRC[2][MAX_SW_PIXELS];
static UBYTE swPixTileNum[2][MAX_SW_PIXELS];
static UBYTE swPixTileHealth[2][MAX_SW_PIXELS];
static UWORD swPixCount[2] = { 0, 0 };
static ULONG swTileMask[2][16];
static BOOL swHasDirtyTiles[2] = { FALSE, FALSE };

/* Castle shockwave demolition timeline state */
static short seqCastle = -1;
static short seqTick = 0;
static WORD seqOriginX = 0;
static WORD seqOriginY = 0;

/* Full 32-color palette detonation flash state */
static short flashTimer = 0;
static USHORT flashColorTable[32];

/* 4x4 Bayer matrix for authentic Amiga dithered shockwave fadeout */
static const UBYTE bayer4[4][4] = {
	{  0,  8,  2, 10 },
	{ 12,  4, 14,  6 },
	{  3, 11,  1,  9 },
	{ 15,  7, 13,  5 }
};

/* ========================================================================= */
/* INTERNAL HELPERS                                                          */
/* ========================================================================= */

static void getCastleOrigin(short castleNum, WORD *ox, WORD *oy) {
	if (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) {
		*ox = 24;
	} else {
		*ox = (WORD)(resolutionX - 24);
	}
	if (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) {
		*oy = 16;
	} else {
		*oy = (WORD)(resolutionY - 16);
	}
}

/* Single-pass Fast RAM -> Chip RAM image + interleaved mask generator (zero Chip RAM reads) */
static void loadSlotFrame(struct ExplosionSlot *slot, short frameIndex) {
	if (!slot || !slot->bob || !slot->chipImage) return;
	if (frameIndex < 0 || frameIndex >= EXPL_FIRE_FRAMES) return;
	if (slot->loadedFrame == frameIndex) return;

	const UWORD *src = explFireballFrames[frameIndex];
	UWORD *dstImg = (UWORD *)slot->chipImage;
	UWORD *dstMsk = (UWORD *)slot->bob->sourceMask;

	for (WORD y = 0; y < EXPL_FIRE_HEIGHT; y++) {
		UWORD s0  = src[0],  s1  = src[1],  s2  = src[2];
		UWORD s3  = src[3],  s4  = src[4],  s5  = src[5];
		UWORD s6  = src[6],  s7  = src[7],  s8  = src[8];
		UWORD s9  = src[9],  s10 = src[10], s11 = src[11];
		UWORD s12 = src[12], s13 = src[13], s14 = src[14];
		src += 15;

		dstImg[0]  = s0;  dstImg[1]  = s1;  dstImg[2]  = s2;
		dstImg[3]  = s3;  dstImg[4]  = s4;  dstImg[5]  = s5;
		dstImg[6]  = s6;  dstImg[7]  = s7;  dstImg[8]  = s8;
		dstImg[9]  = s9;  dstImg[10] = s10; dstImg[11] = s11;
		dstImg[12] = s12; dstImg[13] = s13; dstImg[14] = s14;
		dstImg += 15;

		UWORD m0 = s0 | s3 | s6 | s9  | s12;
		UWORD m1 = s1 | s4 | s7 | s10 | s13;
		UWORD m2 = s2 | s5 | s8 | s11 | s14;

		dstMsk[0]  = m0; dstMsk[1]  = m1; dstMsk[2]  = m2;
		dstMsk[3]  = m0; dstMsk[4]  = m1; dstMsk[5]  = m2;
		dstMsk[6]  = m0; dstMsk[7]  = m1; dstMsk[8]  = m2;
		dstMsk[9]  = m0; dstMsk[10] = m1; dstMsk[11] = m2;
		dstMsk[12] = m0; dstMsk[13] = m1; dstMsk[14] = m2;
		dstMsk += 15;
	}
	slot->loadedFrame = frameIndex;
}

static void spawnFireballBob(WORD centerX, WORD centerY, short startFrame, BOOL preferCoreSlot) {
	int chosen = -1;

	if (preferCoreSlot && explSlots[0].bob) {
		chosen = 0;
	} else {
		/* Prefer an idle secondary slot (1..MAX-1), then slot 0 */
		for (int i = 1; i < MAX_ACTIVE_EXPLOSIONS; i++) {
			if (explSlots[i].bob && !explSlots[i].active) {
				chosen = i;
				break;
			}
		}
		if (chosen < 0) {
			/* Recycle the oldest secondary slot */
			short bestAnim = -1;
			for (int i = 1; i < MAX_ACTIVE_EXPLOSIONS; i++) {
				if (explSlots[i].bob && explSlots[i].animIndex > bestAnim) {
					bestAnim = explSlots[i].animIndex;
					chosen = i;
				}
			}
		}
		if (chosen < 0 && explSlots[0].bob) {
			chosen = 0;
		}
	}

	if (chosen < 0) return;

	WORD x = centerX - (EXPL_FIRE_WIDTH >> 1);
	WORD y = centerY - (EXPL_FIRE_HEIGHT >> 1);
	if (x < 0) x = 0;
	if (x > resolutionX - EXPL_FIRE_WIDTH) x = (WORD)(resolutionX - EXPL_FIRE_WIDTH);
	if (y < 0) y = 0;
	if (y > resolutionY - EXPL_FIRE_HEIGHT) y = (WORD)(resolutionY - EXPL_FIRE_HEIGHT);

	struct ExplosionSlot *s = &explSlots[chosen];
	s->bob->x = x;
	s->bob->y = y;
	s->animIndex = startFrame;
	s->frameCounter = EXPL_TICKS_PER_FRAME;
	s->active = TRUE;
	loadSlotFrame(s, startFrame);
}

static void spawnShockwave(WORD cx, WORD cy, WORD startR, WORD speed, WORD thickness, short life, BOOL isSecondary) {
	int idx = isSecondary ? 1 : 0;
	if (idx >= MAX_SHOCKWAVES) idx = 0;
	shockwaves[idx].active = TRUE;
	shockwaves[idx].cx = cx;
	shockwaves[idx].cy = cy;
	shockwaves[idx].dirX = (cx < (WORD)(resolutionX >> 1)) ? 1 : -1;
	shockwaves[idx].dirY = (cy < (WORD)(resolutionY >> 1)) ? 1 : -1;
	shockwaves[idx].radius = startR;
	shockwaves[idx].speed = speed;
	shockwaves[idx].thickness = thickness;
	shockwaves[idx].age = 0;
	shockwaves[idx].life = life;
	shockwaves[idx].isSecondary = isSecondary;
}

static void applyFlashPalette(short level) {
	if (!vp) return;
	if (level <= 0) {
		LoadRGB4(vp, &initcolortable[0], 32);
		resumeBiomeCopperGradient();
		return;
	}
	if (level > 7) level = 7;

	/* Suspend the biome Copper COLOR00 gradient so tree shadows and borders
	 * flash smoothly in sync with colors 1..31 instead of staying pitch black. */
	suspendBiomeCopperGradient();

	for (int i = 0; i < 32; i++) {
		USHORT c = initcolortable[i];
		WORD r = (c >> 8) & 0xF;
		WORD g = (c >> 4) & 0xF;
		WORD b = c & 0xF;

		/* Warm incandescent white-gold detonation flash across all 32 OCS registers */
		r = r + (((15 - r) * level) >> 3);
		g = g + (((15 - g) * level) >> 3);
		b = b + (((13 - b) * level) >> 3);
		if (r > 15) r = 15;
		if (g > 15) g = 15;
		if (b > 15) b = 15;

		flashColorTable[i] = (USHORT)((r << 8) | (g << 4) | b);
	}
	LoadRGB4(vp, &flashColorTable[0], 32);
}

/* Uniform warm-palette 5-bitplane shockwave plot with exact byte-level save/restore.
 * Pen 18 (0xff3 bright yellow, bits 1&4) or Pen 20 (0xfa1 bright orange, bits 2&4)
 * avoids terrain+16 blue/cyan color artifacts and eliminates full-tile Blitter redraws. */
static inline void plotRingPixel(UBYTE *p0, UBYTE *p1, UBYTE *p2, UBYTE *p3, UBYTE *p4,
                                 WORD px, WORD py, UBYTE pen,
                                 int bufIdx, UWORD *lastDstOff) {
	WORD xByte = px >> 3;
	UWORD dOff = (UWORD)(rowOffScreen[py] + xByte);
	UBYTE mask = bitMaskTab[px & 7];
	UBYTE invMask = (UBYTE)(~mask);

	if (dOff != *lastDstOff) {
		UWORD cnt = swPixCount[bufIdx];
		if (cnt >= MAX_SW_PIXELS) {
			return;
		}
		WORD tc = px >> 4;
		WORD tr = py >> 4;
		swPixDstOff[bufIdx][cnt]     = dOff;
		swPixSaved[bufIdx][cnt][0]   = p0[dOff];
		swPixSaved[bufIdx][cnt][1]   = p1[dOff];
		swPixSaved[bufIdx][cnt][2]   = p2[dOff];
		swPixSaved[bufIdx][cnt][3]   = p3[dOff];
		swPixSaved[bufIdx][cnt][4]   = p4[dOff];
		swPixTileRC[bufIdx][cnt]     = (UWORD)((tr << 5) | (tc & 31));
		swPixTileNum[bufIdx][cnt]    = (UBYTE)playFieldTiles[tr][tc].description.tileNumber;
		swPixTileHealth[bufIdx][cnt] = (UBYTE)playFieldTiles[tr][tc].health;
		swPixCount[bufIdx]           = (UWORD)(cnt + 1);
		*lastDstOff                  = dOff;
	}

	if (pen & 1)  p0[dOff] |= mask; else p0[dOff] &= invMask;
	if (pen & 2)  p1[dOff] |= mask; else p1[dOff] &= invMask;
	if (pen & 4)  p2[dOff] |= mask; else p2[dOff] &= invMask;
	if (pen & 8)  p3[dOff] |= mask; else p3[dOff] &= invMask;
	if (pen & 16) p4[dOff] |= mask; else p4[dOff] &= invMask;
}

#define TRY_PLOT_RING_PT(PX, PY, OCT_LAST) do { \
	WORD _px = (PX); \
	WORD _py = (PY); \
	if ((UWORD)_px < maxW && (UWORD)_py < maxH) { \
		if (ditherThresh == 0 || bayer4[_py & 3][_px & 3] >= ditherThresh) { \
			plotRingPixel(p0, p1, p2, p3, p4, _px, _py, pen, bufIdx, &(OCT_LAST)); \
		} \
	} \
} while (0)

static void drawMidpointRing(UBYTE *p0, UBYTE *p1, UBYTE *p2, UBYTE *p3, UBYTE *p4,
                             WORD cx, WORD cy, BYTE dirX, BYTE dirY,
                             WORD r, UBYTE pen, UBYTE ditherThresh,
                             int bufIdx) {
	if (r <= 1) return;

	UWORD maxW = (UWORD)resolutionX;
	UWORD maxH = (UWORD)resolutionY;
	/* Separate lastDstOff per octant so consecutive arc pixels in the same byte deduplicate cleanly */
	UWORD lastOff0 = 0xFFFF, lastOff1 = 0xFFFF, lastOff2 = 0xFFFF, lastOff3 = 0xFFFF;
	UWORD lastOffInner = 0xFFFF;

	WORD x = r;
	WORD y = 0;
	WORD err = 1 - x;

	while (x >= y) {
		WORD dx = (dirX > 0) ? x : (WORD)(-x);
		WORD dy = (dirY > 0) ? y : (WORD)(-y);
		WORD dxY = (dirX > 0) ? y : (WORD)(-y);
		WORD dyX = (dirY > 0) ? x : (WORD)(-x);

		/* Primary 2 arena-facing octants */
		TRY_PLOT_RING_PT((WORD)(cx + dx),  (WORD)(cy + dy),  lastOff0);
		TRY_PLOT_RING_PT((WORD)(cx + dxY), (WORD)(cy + dyX), lastOff1);

		/* Edge octants only when within corner margin (24px X, 16px Y) */
		if (y <= 24) {
			TRY_PLOT_RING_PT((WORD)(cx - dxY), (WORD)(cy + dyX), lastOff2);
		}
		if (y <= 16) {
			TRY_PLOT_RING_PT((WORD)(cx + dx),  (WORD)(cy - dy),  lastOff3);
		}
		if (x <= 24) {
			TRY_PLOT_RING_PT((WORD)(cx - dx),  (WORD)(cy + dy),  lastOffInner);
			if (y <= 16) {
				TRY_PLOT_RING_PT((WORD)(cx - dx), (WORD)(cy - dy), lastOffInner);
			}
		}
		if (x <= 16) {
			TRY_PLOT_RING_PT((WORD)(cx + dxY), (WORD)(cy - dyX), lastOffInner);
			if (y <= 24) {
				TRY_PLOT_RING_PT((WORD)(cx - dxY), (WORD)(cy - dyX), lastOffInner);
			}
		}

		y++;
		if (err < 0) {
			err += (y << 1) + 1;
		} else {
			x--;
			err += ((y - x) << 1) + 1;
		}
	}
}

#undef TRY_PLOT_RING_PT

/* ========================================================================= */
/* PUBLIC LIFECYCLE & PLAYBACK API                                           */
/* ========================================================================= */

BOOL initAnimation() {
	for (WORD y = 0; y < 256; y++) {
		rowOffScreen[y] = (UWORD)(y * 200);
		rowOffBg[y]     = (UWORD)(y * 40);
	}
	for (int i = 0; i < MAX_ACTIVE_EXPLOSIONS; i++) {
		explSlots[i].bob = NULL;
		explSlots[i].chipImage = NULL;
		explSlots[i].active = FALSE;
		explSlots[i].animIndex = 0;
		explSlots[i].frameCounter = 0;
		explSlots[i].loadedFrame = -1;
	}
	for (int i = 0; i < MAX_SHOCKWAVES; i++) {
		shockwaves[i].active = FALSE;
	}
	for (int b = 0; b < 2; b++) {
		swPixCount[b] = 0;
		swHasDirtyTiles[b] = FALSE;
		for (int r = 0; r < 16; r++) {
			swTileMask[b][r] = 0;
		}
	}
	seqCastle = -1;
	seqTick = 0;
	flashTimer = 0;

	/* Allocate lightweight 32x32 Chip RAM staging buffers + NativeBobs (~5.7 KB total Chip RAM) */
	for (int i = 0; i < MAX_ACTIVE_EXPLOSIONS; i++) {
		explSlots[i].chipImage = (UBYTE *)AllocMem(EXPL_FIRE_FRAME_BYTES, MEMF_CHIP | MEMF_CLEAR);
		if (!explSlots[i].chipImage) {
			dprintf("%s: failed to allocate chipImage slot %d (%ld bytes)\n",
			        __FUNCTION__, i, (ULONG)EXPL_FIRE_FRAME_BYTES);
			closeAnimation();
			return FALSE;
		}

		explSlots[i].bob = createNativeBob(explSlots[i].chipImage, 0, 0,
		                                   EXPL_FIRE_WIDTH, EXPL_FIRE_HEIGHT, EXPL_FIRE_DEPTH);
		if (!explSlots[i].bob) {
			dprintf("%s: failed to create NativeBob slot %d\n", __FUNCTION__, i);
			closeAnimation();
			return FALSE;
		}

		loadSlotFrame(&explSlots[i], 0);
	}

	dprintf("%s: initialized %d volumetric 32x32 BOB slots + shockwave engine\n",
	        __FUNCTION__, MAX_ACTIVE_EXPLOSIONS);
	return TRUE;
}

void closeAnimation() {
	stopScreenQuake();
	if (flashTimer > 0) {
		flashTimer = 0;
		applyFlashPalette(0);
	}
	seqCastle = -1;
	seqTick = 0;
	for (int b = 0; b < 2; b++) {
		swPixCount[b] = 0;
		swHasDirtyTiles[b] = FALSE;
		for (int r = 0; r < 16; r++) {
			swTileMask[b][r] = 0;
		}
	}

	for (int i = 0; i < MAX_SHOCKWAVES; i++) {
		shockwaves[i].active = FALSE;
	}

	for (int i = 0; i < MAX_ACTIVE_EXPLOSIONS; i++) {
		explSlots[i].active = FALSE;
		explSlots[i].loadedFrame = -1;
		if (explSlots[i].bob != NULL) {
			deleteNativeBob(explSlots[i].bob);
			explSlots[i].bob = NULL;
		}
		if (explSlots[i].chipImage != NULL) {
			FreeMem(explSlots[i].chipImage, EXPL_FIRE_FRAME_BYTES);
			explSlots[i].chipImage = NULL;
		}
	}
}

void startExplosion(short x, short y, struct RastPort *rp) {
	if (!explSlots[0].bob) return;
	spawnFireballBob((WORD)(x + (EXPL_FIRE_WIDTH >> 1)),
	                 (WORD)(y + (EXPL_FIRE_HEIGHT >> 1)),
	                 0, TRUE);
}

void startCastleExplosionSequence(short castleNum) {
	if (castleNum < 0 || castleNum > 3) return;

	if (!explSlots[0].bob) {
		clearCastleWalls(castleNum);
		return;
	}

	/* If a previous castle sequence was still running, finish demolishing it cleanly */
	if (seqCastle >= 0 && seqCastle != castleNum) {
		demolishCastleAtRadius(seqCastle, 200, NULL, NULL, 0);
	}

	seqCastle = castleNum;
	seqTick = 0;
	getCastleOrigin(castleNum, &seqOriginX, &seqOriginY);

	/* Phase 0 (T=0): Incandescent sanctum buildup + pre-detonation rumble */
	playThunder();
	startScreenQuake(6);
	spawnFireballBob(seqOriginX, seqOriginY, 0, TRUE);
}

void eraseExplosion(struct RastPort *rp) {
	if (!rp || !rp->BitMap) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;

	/* 1. Fast 5-plane byte restore in reverse order for all shockwave pixels.
	 *    Skips any byte whose underlying tile was freshly demolished/damaged
	 *    (since damageTile/demolishCastleAtRadius already redrew both buffers). */
	UWORD pixCnt = swPixCount[bufIdx];
	if (pixCnt > 0) {
		if (rp->BitMap->Depth >= 5) {
			UBYTE *p0 = (UBYTE *)rp->BitMap->Planes[0];
			UBYTE *p1 = (UBYTE *)rp->BitMap->Planes[1];
			UBYTE *p2 = (UBYTE *)rp->BitMap->Planes[2];
			UBYTE *p3 = (UBYTE *)rp->BitMap->Planes[3];
			UBYTE *p4 = (UBYTE *)rp->BitMap->Planes[4];
			const UWORD *dOffs   = swPixDstOff[bufIdx];
			const UWORD *tileRCs = swPixTileRC[bufIdx];
			const UBYTE *tNums   = swPixTileNum[bufIdx];
			const UBYTE *tHealth = swPixTileHealth[bufIdx];

			WaitBlit();
			for (short k = (short)pixCnt - 1; k >= 0; k--) {
				UWORD rc = tileRCs[k];
				WORD tr = (WORD)(rc >> 5);
				WORD tc = (WORD)(rc & 31);
				if ((UBYTE)playFieldTiles[tr][tc].description.tileNumber == tNums[k] &&
				    (UBYTE)playFieldTiles[tr][tc].health == tHealth[k]) {
					UWORD dOff = dOffs[k];
					p0[dOff] = swPixSaved[bufIdx][k][0];
					p1[dOff] = swPixSaved[bufIdx][k][1];
					p2[dOff] = swPixSaved[bufIdx][k][2];
					p3[dOff] = swPixSaved[bufIdx][k][3];
					p4[dOff] = swPixSaved[bufIdx][k][4];
				}
			}
		}
		swPixCount[bufIdx] = 0;
	}

	/* 2. Merge all fireball BOBs and non-grass shockwave tiles into one deduplicated bitmask */
	ULONG mergedMask[16];
	BOOL anyDirtyTile = FALSE;

	if (swHasDirtyTiles[bufIdx]) {
		for (int r = 0; r < 16; r++) {
			mergedMask[r] = swTileMask[bufIdx][r];
			swTileMask[bufIdx][r] = 0;
		}
		swHasDirtyTiles[bufIdx] = FALSE;
		anyDirtyTile = TRUE;
	} else {
		for (int r = 0; r < 16; r++) {
			mergedMask[r] = 0;
		}
	}

	WORD maxCols = (WORD)(resolutionX >> 4);
	WORD maxRows = (WORD)(resolutionY >> 4);

	for (int i = MAX_ACTIVE_EXPLOSIONS - 1; i >= 0; i--) {
		struct NativeBob *bob = explSlots[i].bob;
		if (!bob || bob->firstFrame[bufIdx]) continue;

		WORD x = bob->oldX[bufIdx];
		WORD y = bob->oldY[bufIdx];
		WORD w = bob->width;
		WORD h = bob->height;
		bob->firstFrame[bufIdx] = TRUE;

		if (x + w <= 0 || x >= resolutionX || y + h <= 0 || y >= resolutionY) {
			continue;
		}

		WORD startCol = (x < 0) ? 0 : (WORD)(x >> 4);
		WORD endCol   = (WORD)((x + w - 1) >> 4);
		WORD startRow = (y < 0) ? 0 : (WORD)(y >> 4);
		WORD endRow   = (WORD)((y + h - 1) >> 4);

		if (endCol >= maxCols) endCol = (WORD)(maxCols - 1);
		if (endRow >= maxRows) endRow = (WORD)(maxRows - 1);

		ULONG colBits = 0;
		for (WORD c = startCol; c <= endCol; c++) {
			colBits |= (1UL << c);
		}
		for (WORD r = startRow; r <= endRow; r++) {
			mergedMask[r] |= colBits;
		}
		anyDirtyTile = TRUE;
	}

	if (anyDirtyTile) {
		restoreDirtyTileMask(mergedMask, rp);
	}
}

void updateExplosion() {
	updateScreenQuake();
	updateCastleDebris();

	/* 1. Full 32-color palette detonation flash decay */
	if (flashTimer > 0) {
		flashTimer--;
		applyFlashPalette(flashTimer);
	}

	/* 2. Advance active volumetric fireball BOBs */
	for (int i = 0; i < MAX_ACTIVE_EXPLOSIONS; i++) {
		struct ExplosionSlot *s = &explSlots[i];
		if (!s->active || !s->bob) continue;

		s->frameCounter--;
		if (s->frameCounter <= 0) {
			s->frameCounter = EXPL_TICKS_PER_FRAME;
			s->animIndex++;
			if (s->animIndex >= EXPL_FIRE_FRAMES) {
				s->active = FALSE;
				s->animIndex = 0;
			} else {
				loadSlotFrame(s, s->animIndex);
			}
		}
	}

	/* 3. Advance expanding shockwave rings */
	for (int i = 0; i < MAX_SHOCKWAVES; i++) {
		if (!shockwaves[i].active) continue;
		shockwaves[i].radius += shockwaves[i].speed;
		shockwaves[i].age++;
		if (shockwaves[i].age >= shockwaves[i].life) {
			shockwaves[i].active = FALSE;
		}
	}

	/* 4. Advance Variant B Shockwave Shatter castle timeline */
	if (seqCastle >= 0) {
		seqTick++;

		if (seqTick == 4) {
			/* Second rapid buildup flash pulse right before main detonation */
			spawnFireballBob(seqOriginX, seqOriginY, 0, TRUE);
		} else if (seqTick == 7) {
			/* MAIN DETONATION: burn sanctum under white-hot core, launch primary shockwave! */
			demolishCastleSanctum(seqCastle);
			playExplosion();
			startScreenQuake(16);
			flashTimer = 7;
			applyFlashPalette(7);

			spawnShockwave(seqOriginX, seqOriginY, 6, 4, 3, 28, FALSE);
			spawnFireballBob(seqOriginX, seqOriginY, 0, TRUE);
			triggerCastleDebris(seqCastle, 0);
		} else if (seqTick == 13) {
			/* Trailing crisp cyan-white secondary pressure wave */
			spawnShockwave(seqOriginX, seqOriginY, 6, 3, 2, 24, TRUE);
		} else if (seqTick == 18) {
			/* Main outer wall breach crunch */
			playExplosion();
			startScreenQuake(9);
			if (flashTimer < 4) {
				flashTimer = 4;
				applyFlashPalette(4);
			}
		}

		/* Per-tile wavefront shatter synced to primary shockwave radius (capped at 2 tiles/frame) */
		if (seqTick >= 8 && seqTick <= 35 && shockwaves[0].active) {
			WORD popX[2], popY[2];
			short pops = demolishCastleAtRadius(seqCastle, shockwaves[0].radius, popX, popY, 2);
			for (short p = 0; p < pops; p++) {
				/* Spawn at most 1 overlapping secondary blast per frame to avoid loadSlotFrame spikes */
				if (p == 0) {
					spawnFireballBob(popX[p], popY[p], 1, FALSE);
				}
				/* Launch radial shrapnel hardware sprite outward from this exact brick */
				spawnShockwaveShrapnel(seqCastle, popX[p], popY[p], seqOriginX, seqOriginY);
			}
		}

		if (seqTick >= 36) {
			/* Safety sweep guarantees every tile in the quadrant is converted on PAL & NTSC */
			demolishCastleAtRadius(seqCastle, 200, NULL, NULL, 0);
			seqCastle = -1;
			seqTick = 0;
		}
	}
}

void drawExplosion(struct RastPort *rp) {
	if (!rp || !rp->BitMap) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;

	/* 1. Render expanding shockwave rings directly into the active hidden BitMap */
	BOOL anyRing = FALSE;
	for (int i = 0; i < MAX_SHOCKWAVES; i++) {
		if (shockwaves[i].active) {
			anyRing = TRUE;
			break;
		}
	}

	if (anyRing && rp->BitMap->Depth >= 5) {
		UBYTE *p0 = (UBYTE *)rp->BitMap->Planes[0];
		UBYTE *p1 = (UBYTE *)rp->BitMap->Planes[1];
		UBYTE *p2 = (UBYTE *)rp->BitMap->Planes[2];
		UBYTE *p3 = (UBYTE *)rp->BitMap->Planes[3];
		UBYTE *p4 = (UBYTE *)rp->BitMap->Planes[4];

		WaitBlit();
		for (int i = 0; i < MAX_SHOCKWAVES; i++) {
			struct ShockwaveRing *sw = &shockwaves[i];
			if (!sw->active) continue;

			/* Ordered Bayer fadeout in the final 40% of the ring's life */
			UBYTE dither = 0;
			short fadeStart = (short)((sw->life * 3) / 5);
			if (sw->age > fadeStart) {
				short remain = (short)(sw->life - fadeStart);
				if (remain > 0) {
					dither = (UBYTE)(((sw->age - fadeStart) * 14) / remain);
				}
			}

			if (!sw->isSecondary) {
				/* Primary blast wave: bright yellow crest (pen 18) + dithered orange halo (pen 20) */
				UBYTE haloDither = (UBYTE)(dither + 4);
				if (haloDither > 15) haloDither = 15;
				drawMidpointRing(p0, p1, p2, p3, p4, sw->cx, sw->cy, sw->dirX, sw->dirY,
				                 sw->radius, 18, dither, bufIdx);
				drawMidpointRing(p0, p1, p2, p3, p4, sw->cx, sw->cy, sw->dirX, sw->dirY,
				                 (WORD)(sw->radius + 1), 20, haloDither, bufIdx);
			} else {
				/* Secondary trailing pressure wave in warm gold (pen 19) */
				drawMidpointRing(p0, p1, p2, p3, p4, sw->cx, sw->cy, sw->dirX, sw->dirY,
				                 sw->radius, 19, dither, bufIdx);
			}
		}
	}

	/* 2. Render overlapping volumetric fireball BOBs on top of the shockwave */
	for (int i = 0; i < MAX_ACTIVE_EXPLOSIONS; i++) {
		if (explSlots[i].active && explSlots[i].bob) {
			drawNativeBob(explSlots[i].bob, rp);
		}
	}
}

BOOL isExplosionActive() {
	if (seqCastle >= 0) return TRUE;
	if (flashTimer > 0) return TRUE;
	if (isCastleDebrisActive()) return TRUE;
	if (swPixCount[0] > 0 || swPixCount[1] > 0) return TRUE;
	if (swHasDirtyTiles[0] || swHasDirtyTiles[1]) return TRUE;

	for (int i = 0; i < MAX_SHOCKWAVES; i++) {
		if (shockwaves[i].active) return TRUE;
	}
	for (int i = 0; i < MAX_ACTIVE_EXPLOSIONS; i++) {
		if (explSlots[i].active) return TRUE;
		if (explSlots[i].bob && (!explSlots[i].bob->firstFrame[0] || !explSlots[i].bob->firstFrame[1])) {
			return TRUE;
		}
	}
	return FALSE;
}

void showExplosion() {
	updateExplosion();
}

void showDirection(short direction) {
}
