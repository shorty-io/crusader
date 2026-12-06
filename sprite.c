#include "debug.h"
#include <stdio.h>
#include <clib/graphics_protos.h>
#include <clib/intuition_protos.h>
#include <clib/exec_protos.h>
#include <proto/graphics.h>
#include <graphics/sprite.h>
#include "sprite.h"
#include "crusader.h"
#include "castle.h"
#include "joystick.h"
#include "system.h"
#include "bob.h"
#include "paddle_images.h"

static UBYTE *hImgCastle[4] = { NULL, NULL, NULL, NULL };
static UBYTE *vImgCastle[4] = { NULL, NULL, NULL, NULL };
static UBYTE *skullImg = NULL;
static UBYTE *emptyImg = NULL;

/* Distinct heraldic cross pen per castle (on the white shield):
 *   0 (Lower-Left / P1): Pen 20 (0xfa1 rich gold-amber, matching gold helmet)
 *   1 (Lower-Right / P2): Pen 22 (0x27e royal blue)
 *   2 (Upper-Left):       Pen 24 (0xe21 classic crimson red)
 *   3 (Upper-Right):      Pen 6  (0x242 emerald green) */
static const UBYTE castleCrossPen[4] = { 20, 22, 24, 6 };

static void convertAndTintPaddle(const UWORD *src, UWORD *dst, UBYTE targetPen) {
	if (!src || !dst) return;
	for (WORD y = 0; y < PADDLE_HEIGHT; y++) {
		UWORD outPlane[PADDLE_DEPTH][PADDLE_WORD_WIDTH];
		for (WORD w = 0; w < PADDLE_WORD_WIDTH; w++) {
			UWORD inPlane[PADDLE_DEPTH];
			for (WORD p = 0; p < PADDLE_DEPTH; p++) {
				inPlane[p] = src[(p * PADDLE_HEIGHT + y) * PADDLE_WORD_WIDTH + w];
				outPlane[p][w] = 0;
			}
			for (WORD b = 0; b < 16; b++) {
				UWORD bit = (UWORD)(1U << b);
				UBYTE pen = 0;
				for (WORD p = 0; p < PADDLE_DEPTH; p++) {
					if (inPlane[p] & bit) pen |= (UBYTE)(1U << p);
				}
				/* Recolor red cross pixels (pens 24, 28, 29, 30) to this castle's heraldic pen */
				if (pen == 24 || pen == 28 || pen == 29 || pen == 30) {
					pen = targetPen;
				}
				for (WORD p = 0; p < PADDLE_DEPTH; p++) {
					if (pen & (1U << p)) outPlane[p][w] |= bit;
				}
			}
		}
		for (WORD p = 0; p < PADDLE_DEPTH; p++) {
			for (WORD w = 0; w < PADDLE_WORD_WIDTH; w++) {
				*dst++ = outPlane[p][w];
			}
		}
	}
}

BOOL initSprites() {
	/**
	 * Set all memory and BOB pointers to NULL for an orderly cleanup.
	 */
	for(int i = 0; i < 4; i++) {
		castles[i].bob = NULL;
		castles[i].paddleHorizontal = NULL;
		castles[i].paddleVertical = NULL;
		castles[i].skull = NULL;
		castles[i].empty = NULL;
		hImgCastle[i] = NULL;
		vImgCastle[i] = NULL;
	}

	for(int i = 0; i < 4; i++) {
		hImgCastle[i] = (UBYTE *)AllocMem(PADDLE_FRAME_BYTES, MEMF_CHIP);
		vImgCastle[i] = (UBYTE *)AllocMem(PADDLE_FRAME_BYTES, MEMF_CHIP);
		if(!hImgCastle[i] || !vImgCastle[i]) {
			dprintf("Not enough chip memory for paddle images!\n");
			closeSprites();
			return FALSE;
		}
	}

	skullImg = (UBYTE *)AllocMem(PADDLE_FRAME_BYTES, MEMF_CHIP);
	emptyImg = (UBYTE *)AllocMem(PADDLE_FRAME_BYTES, MEMF_CHIP);

	if(!skullImg || !emptyImg) {
		dprintf("Not enough chip memory for paddle images!\n");
		closeSprites();
		return FALSE;
	}

	for(int i = 0; i < 4; i++) {
		convertAndTintPaddle((const UWORD *)horizontalPaddleImage, (UWORD *)hImgCastle[i], castleCrossPen[i]);
		convertAndTintPaddle((const UWORD *)verticalPaddleImage, (UWORD *)vImgCastle[i], castleCrossPen[i]);
	}
	convertPlanarToInterleaved((const UWORD *)skullImage, (UWORD *)skullImg, PADDLE_WORD_WIDTH, PADDLE_HEIGHT, PADDLE_DEPTH);
	convertPlanarToInterleaved((const UWORD *)emptyPaddleImage, (UWORD *)emptyImg, PADDLE_WORD_WIDTH, PADDLE_HEIGHT, PADDLE_DEPTH);

	for(int i = 0; i < 4; i++) {
		castles[i].paddleHorizontal = hImgCastle[i];
		castles[i].paddleVertical = vImgCastle[i];
		castles[i].skull = skullImg;
		castles[i].empty = emptyImg;
		castles[i].actualAxis = Horizontal;
		castles[i].lastDrawnAxis[0] = (PaddleAxis)0;
		castles[i].lastDrawnAxis[1] = (PaddleAxis)0;
		castles[i].isDestroyed = FALSE;
		castles[i].remainingBombs = 9;

		castles[i].bob = createNativeBob(castles[i].paddleHorizontal, 0, 0, PADDLE_WIDTH, PADDLE_HEIGHT, PADDLE_DEPTH);
		if(!castles[i].bob) {
			dprintf("Unable to create NativeBob for castle %d\n", i);
			closeSprites();
			return FALSE;
		}
	}

	initDamageArrows();

	return TRUE;
}

void closeSprites() {
	closeDamageArrows();

	for(int i = 0; i < 4; i++) {
		if(castles[i].bob != NULL) {
			deleteNativeBob(castles[i].bob);
			castles[i].bob = NULL;
		}
		if(hImgCastle[i]) { FreeMem(hImgCastle[i], PADDLE_FRAME_BYTES); hImgCastle[i] = NULL; }
		if(vImgCastle[i]) { FreeMem(vImgCastle[i], PADDLE_FRAME_BYTES); vImgCastle[i] = NULL; }
	}

	if(skullImg) { FreeMem(skullImg, PADDLE_FRAME_BYTES); skullImg = NULL; }
	if(emptyImg) { FreeMem(emptyImg, PADDLE_FRAME_BYTES); emptyImg = NULL; }

	for(int i = 0; i < 4; i++) {
		castles[i].paddleHorizontal = NULL;
		castles[i].paddleVertical = NULL;
		castles[i].skull = NULL;
		castles[i].empty = NULL;
	}
}

void setPaddleBiome(int biome) {
	const UWORD *hSrc = (biome == 3) ? (const UWORD *)horizontalWinterPaddleImage : (const UWORD *)horizontalPaddleImage;
	const UWORD *vSrc = (biome == 3) ? (const UWORD *)verticalWinterPaddleImage   : (const UWORD *)verticalPaddleImage;

	for(int i = 0; i < 4; i++) {
		if(hImgCastle[i]) convertAndTintPaddle(hSrc, (UWORD *)hImgCastle[i], castleCrossPen[i]);
		if(vImgCastle[i]) convertAndTintPaddle(vSrc, (UWORD *)vImgCastle[i], castleCrossPen[i]);
		castles[i].paddleHorizontal = hImgCastle[i];
		castles[i].paddleVertical = vImgCastle[i];
		if(!castles[i].isDestroyed && !castles[i].skullIsShown && castles[i].bob) {
			if(castles[i].actualAxis == Horizontal) {
				changeImage(castles[i].bob, castles[i].paddleHorizontal);
			} else {
				changeImage(castles[i].bob, castles[i].paddleVertical);
			}
		}
	}
}

/* ========================================================================= */
/* DAMAGE ARROWS HARDWARE SPRITE SYSTEM                                      */
/* ========================================================================= */

#define NUM_DAMAGE_SPRITES 6
#define ARROW_SPRITE_HEIGHT 8
#define ARROW_SPRITE_WORDS (2 + (ARROW_SPRITE_HEIGHT * 2) + 2) /* 20 words = 40 bytes */
#define ARROW_SPRITE_BYTES (ARROW_SPRITE_WORDS * sizeof(UWORD))

/* 16x8 1-bit arrow patterns (left-aligned, 6x6 arrow graphics) */
static const UWORD arrowPatterns[8][8] = {
	/* 0: DOWN: V pointing down */
	{ 0xe000, 0xe000, 0x4000, 0xa000, 0x4000, 0x0000, 0x0000, 0x0000 },
	/* 1: UP: ^ pointing up */
	{ 0x4000, 0xa000, 0x4000, 0xe000, 0xe000, 0x0000, 0x0000, 0x0000 },
	/* 2: RIGHT: > pointing right */
	{ 0x0000, 0x6400, 0x3e00, 0x3e00, 0x6400, 0x0000, 0x0000, 0x0000 },
	/* 3: LEFT: < pointing left */
	{ 0x0000, 0x4c00, 0xf800, 0xf800, 0x4c00, 0x0000, 0x0000, 0x0000 },
	/* 4: DOWN_LEFT: pointing down-left */
	{ 0x0c00, 0x1c00, 0x7800, 0xe000, 0xc000, 0x8000, 0x0000, 0x0000 },
	/* 5: UP_LEFT: pointing up-left */
	{ 0x8000, 0xc000, 0xe000, 0x7800, 0x1c00, 0x0c00, 0x0000, 0x0000 },
	/* 6: DOWN_RIGHT: pointing down-right */
	{ 0xc000, 0xe000, 0x7800, 0x1c00, 0x0c00, 0x0400, 0x0000, 0x0000 },
	/* 7: UP_RIGHT: pointing up-right */
	{ 0x0400, 0x0c00, 0x1c00, 0x7800, 0xe000, 0xc000, 0x0000, 0x0000 }
};

/* 16x8 1-bit point-blank impact spark patterns (centered at bit 14, line 2) */
static const UWORD sparkPatterns[3][8] = {
	/* Frame 0: 3x3 compact hot spark */
	{ 0x0000, 0x4000, 0xe000, 0x4000, 0x0000, 0x0000, 0x0000, 0x0000 },
	/* Frame 1: 5x5 starburst */
	{ 0xa000, 0x4000, 0xe000, 0x4000, 0xa000, 0x0000, 0x0000, 0x0000 },
	/* Frame 2: 5x3 horizontal flash */
	{ 0x0000, 0x4000, 0xf800, 0x4000, 0x0000, 0x0000, 0x0000, 0x0000 }
};

/* 16x8 1-bit flying debris / rock chip patterns (centered at bit 14, line 2) */
static const UWORD debrisPatterns[3][8] = {
	/* Frame 0: 2x2 chip */
	{ 0x0000, 0x6000, 0x6000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
	/* Frame 1: 1x2 dot */
	{ 0x0000, 0x4000, 0x4000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
	/* Frame 2: 3x2 jagged chip */
	{ 0x0000, 0xe000, 0x2000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 }
};

static struct SimpleSprite damageSimpleSprites[NUM_DAMAGE_SPRITES];
static UWORD *damageSpriteData[NUM_DAMAGE_SPRITES];
static BOOL damageSpriteAllocated[NUM_DAMAGE_SPRITES];
static BOOL castleDebrisActive = FALSE;
static WORD arrowAnimStep = 0;

void initDamageArrows() {
	arrowAnimStep = 0;
	for (int i = 0; i < NUM_DAMAGE_SPRITES; i++) {
		damageSpriteData[i] = NULL;
		damageSpriteAllocated[i] = FALSE;
		damageSimpleSprites[i].num = 0;

		damageSpriteData[i] = (UWORD *)AllocMem(ARROW_SPRITE_BYTES, MEMF_CHIP | MEMF_CLEAR);
		if (!damageSpriteData[i]) {
			dprintf("Unable to allocate Chip RAM for damage sprite %d\n", i);
			continue;
		}

		/* Request hardware sprite channels 2..7 */
		WORD spriteNum = GetSprite(&damageSimpleSprites[i], 2 + i);
		if (spriteNum >= 0) {
			damageSpriteAllocated[i] = TRUE;
			damageSimpleSprites[i].height = ARROW_SPRITE_HEIGHT;
			damageSimpleSprites[i].posctldata = damageSpriteData[i];

			/* Keep invisible until activated */
			if (vp) {
				MoveSprite(vp, &damageSimpleSprites[i], 0, 300);
			}
		} else {
			dprintf("Unable to allocate hardware sprite channel %d\n", 2 + i);
		}
	}
}

void closeDamageArrows() {
	hideCastleDebris();
	for (int i = 0; i < NUM_DAMAGE_SPRITES; i++) {
		if (damageSpriteAllocated[i]) {
			if (vp) {
				MoveSprite(vp, &damageSimpleSprites[i], 0, 300);
			}
			FreeSprite(damageSimpleSprites[i].num);
			damageSpriteAllocated[i] = FALSE;
		}
		if (damageSpriteData[i]) {
			FreeMem(damageSpriteData[i], ARROW_SPRITE_BYTES);
			damageSpriteData[i] = NULL;
		}
	}
}

static BOOL damageSpriteHidden[NUM_DAMAGE_SPRITES] = { FALSE, FALSE, FALSE, FALSE, FALSE, FALSE };

static void setSpritePattern(int spriteIdx, const UWORD pat[8]) {
	if (spriteIdx < 0 || spriteIdx >= NUM_DAMAGE_SPRITES || !damageSpriteData[spriteIdx]) return;
	damageSpriteHidden[spriteIdx] = FALSE;
	UWORD *data = damageSpriteData[spriteIdx];
	for (int line = 0; line < 8; line++) {
		UWORD p = pat[line];
		/* Both planes 1 -> color 3 (fire flame orange 0xfa1) */
		data[2 + line * 2]     = p;
		data[2 + line * 2 + 1] = p;
	}
}

static void setSpriteArrowPattern(int spriteIdx, int dir) {
	setSpritePattern(spriteIdx, arrowPatterns[dir]);
}

static void hideArrowSprite(int spriteIdx) {
	if (spriteIdx < 0 || spriteIdx >= NUM_DAMAGE_SPRITES || !damageSpriteAllocated[spriteIdx]) return;
	if (damageSpriteHidden[spriteIdx]) return;
	damageSpriteHidden[spriteIdx] = TRUE;
	/* Clear all pixel data so sprite is completely transparent */
	if (damageSpriteData[spriteIdx]) {
		for (int w = 2; w < ARROW_SPRITE_WORDS; w++) {
			damageSpriteData[spriteIdx][w] = 0;
		}
	}
	/* Move off-screen below visible PAL/NTSC raster (Y=300) */
	if (vp) {
		MoveSprite(vp, &damageSimpleSprites[spriteIdx], 0, 300);
	}
}

void hideAllDamageArrows() {
	for (int i = 0; i < NUM_DAMAGE_SPRITES; i++) {
		damageSpriteHidden[i] = FALSE;
		hideArrowSprite(i);
	}
}

void updateDamageArrows() {
	if (!vp) return;
	if (castleDebrisActive) return; /* Debris particle system takes exclusive priority over hardware sprites 2..7 */

	arrowAnimStep = (arrowAnimStep + 1) % 1500;

	for (int b = 0; b < NUMBER_OF_BALLS; b++) {
		int baseSprite = b * 3;
		short cNum = ball[b].hold;

		/* Only active when ball is held by an alive castle with fire button held */
		if (cNum < 0 || cNum > 3 || castles[cNum].isDestroyed || !firePressed(castles[cNum].joyState)) {
			hideArrowSprite(baseSprite);
			hideArrowSprite(baseSprite + 1);
			hideArrowSprite(baseSprite + 2);
			continue;
		}

		/* Determine damage ray direction and target tile */
		int dir = ARROW_DIR_DOWN;
		Tile *targetTile = findTargetDamageTile(&ball[b], cNum, &dir);

		/* If no healthy tile in the line of damage, hide sprites */
		if (!targetTile) {
			hideArrowSprite(baseSprite);
			hideArrowSprite(baseSprite + 1);
			hideArrowSprite(baseSprite + 2);
			continue;
		}

		/* Shield boundaries (11x11 heater shield):
		 * X: [castles[cNum].posX + 2 .. castles[cNum].posX + 13] (center = +7)
		 * Y: [castles[cNum].posY + 4 .. castles[cNum].posY + 15] (center = +9)
		 *
		 * Start arrows from the facing outer edge of the shield so they do not cross over it.
		 */
		WORD startX = castles[cNum].posX + 7;
		WORD startY = castles[cNum].posY + 9;
		WORD targetX = startX;
		WORD targetY = startY;

		/* Calculate effective penetration depth if tile is damaged (less than 100% health).
		 * MAX_TILE_HEALTH = 20. Damage erosion penetrates up to ~14 pixels into the 16x16 tile.
		 */
		WORD damageDepth = 0;
		if (targetTile->health < MAX_TILE_HEALTH) {
			WORD damageStage = MAX_TILE_HEALTH - targetTile->health;
			if (damageStage < 0) damageStage = 0;
			if (damageStage > 20) damageStage = 20;
			/* (damageStage * 14 + 10) / 20 gives 0..14 pixels penetration */
			damageDepth = (damageStage * 14 + 10) / 20;
		}

		if (dir == ARROW_DIR_DOWN) {
			startY = castles[cNum].posY + 15;
			targetY = targetTile->y - 5 + damageDepth;
		} else if (dir == ARROW_DIR_UP) {
			startY = castles[cNum].posY + 4 - 5;
			targetY = targetTile->y + 16 - damageDepth;
		} else if (dir == ARROW_DIR_RIGHT) {
			startX = castles[cNum].posX + 13;
			targetX = targetTile->x - 5 + damageDepth;
		} else if (dir == ARROW_DIR_LEFT) {
			startX = castles[cNum].posX + 2 - 5;
			targetX = targetTile->x + 16 - damageDepth;
		} else if (dir == ARROW_DIR_DOWN_LEFT) {
			startX = castles[cNum].posX + 2 - 4;
			startY = castles[cNum].posY + 15;
			targetX = targetTile->x + 16 - damageDepth;
			targetY = targetTile->y - 4 + damageDepth;
		} else if (dir == ARROW_DIR_UP_LEFT) {
			startX = castles[cNum].posX + 2 - 4;
			startY = castles[cNum].posY + 4 - 5;
			targetX = targetTile->x + 16 - damageDepth;
			targetY = targetTile->y + 16 - damageDepth;
		} else if (dir == ARROW_DIR_DOWN_RIGHT) {
			startX = castles[cNum].posX + 13;
			startY = castles[cNum].posY + 15;
			targetX = targetTile->x - 4 + damageDepth;
			targetY = targetTile->y - 4 + damageDepth;
		} else if (dir == ARROW_DIR_UP_RIGHT) {
			startX = castles[cNum].posX + 13;
			startY = castles[cNum].posY + 4 - 5;
			targetX = targetTile->x - 4 + damageDepth;
			targetY = targetTile->y + 16 - damageDepth;
		}

		WORD deltaX = targetX - startX;
		WORD deltaY = targetY - startY;
		WORD distAbsX = abs(deltaX);
		WORD distAbsY = abs(deltaY);
		WORD totalDist = (distAbsX > distAbsY) ? distAbsX : distAbsY;

		if (totalDist < 12) {
			/* Point-blank impact: not enough room for flying arrows.
			 * Display an animated impact spark and spraying debris along the contact seam.
			 */
			WORD contactX = startX;
			WORD contactY = startY;

			if (dir == ARROW_DIR_DOWN) {
				contactY = targetTile->y + (damageDepth >> 1);
			} else if (dir == ARROW_DIR_UP) {
				contactY = targetTile->y + 16 - (damageDepth >> 1);
			} else if (dir == ARROW_DIR_RIGHT) {
				contactX = targetTile->x + (damageDepth >> 1);
			} else if (dir == ARROW_DIR_LEFT) {
				contactX = targetTile->x + 16 - (damageDepth >> 1);
			} else if (dir == ARROW_DIR_DOWN_LEFT) {
				contactX = targetTile->x + 16 - (damageDepth >> 1);
				contactY = targetTile->y + (damageDepth >> 1);
			} else if (dir == ARROW_DIR_UP_LEFT) {
				contactX = targetTile->x + 16 - (damageDepth >> 1);
				contactY = targetTile->y + 16 - (damageDepth >> 1);
			} else if (dir == ARROW_DIR_DOWN_RIGHT) {
				contactX = targetTile->x + (damageDepth >> 1);
				contactY = targetTile->y + (damageDepth >> 1);
			} else if (dir == ARROW_DIR_UP_RIGHT) {
				contactX = targetTile->x + (damageDepth >> 1);
				contactY = targetTile->y + 16 - (damageDepth >> 1);
			}

			/* 1. Center impact spark (Sprite 1): jittering crackle directly at the seam */
			int sCenter = baseSprite + 1;
			if (damageSpriteAllocated[sCenter]) {
				int sparkFrame = (arrowAnimStep >> 1) % 3;
				setSpritePattern(sCenter, sparkPatterns[sparkFrame]);
				WORD jitter = (arrowAnimStep & 1) ? 1 : -1;
				WORD spkX = contactX - 1 + ((dir == ARROW_DIR_DOWN || dir == ARROW_DIR_UP) ? jitter : 0);
				WORD spkY = contactY - 2 + ((dir == ARROW_DIR_RIGHT || dir == ARROW_DIR_LEFT) ? jitter : 0);
				MoveSprite(vp, &damageSimpleSprites[sCenter], spkX, spkY);
			}

			/* 2. Left / Negative debris spray (Sprite 0): sprays outward away from contact */
			int sLeft = baseSprite;
			if (damageSpriteAllocated[sLeft]) {
				WORD cycle0 = arrowAnimStep % 8;
				WORD spread0 = cycle0 * 2;
				WORD lift0 = (cycle0 < 4) ? cycle0 : (7 - cycle0);
				setSpritePattern(sLeft, debrisPatterns[cycle0 % 3]);

				WORD debX = contactX - 1;
				WORD debY = contactY - 2;
				if (dir == ARROW_DIR_DOWN) {
					debX -= (3 + spread0);
					debY -= lift0;
				} else if (dir == ARROW_DIR_UP) {
					debX -= (3 + spread0);
					debY += lift0;
				} else if (dir == ARROW_DIR_RIGHT) {
					debX -= lift0;
					debY -= (3 + spread0);
				} else if (dir == ARROW_DIR_LEFT) {
					debX += lift0;
					debY -= (3 + spread0);
				} else if (dir == ARROW_DIR_DOWN_LEFT) {
					debX += (2 + spread0);
					debY -= (2 + spread0);
				} else if (dir == ARROW_DIR_UP_LEFT) {
					debX += (2 + spread0);
					debY += (2 + spread0);
				} else if (dir == ARROW_DIR_DOWN_RIGHT) {
					debX -= (2 + spread0);
					debY -= (2 + spread0);
				} else if (dir == ARROW_DIR_UP_RIGHT) {
					debX += (2 + spread0);
					debY += (2 + spread0);
				}
				MoveSprite(vp, &damageSimpleSprites[sLeft], debX, debY);
			}

			/* 3. Right / Positive debris spray (Sprite 2): sprays outward away from contact */
			int sRight = baseSprite + 2;
			if (damageSpriteAllocated[sRight]) {
				WORD cycle2 = (arrowAnimStep + 4) % 8;
				WORD spread2 = cycle2 * 2;
				WORD lift2 = (cycle2 < 4) ? cycle2 : (7 - cycle2);
				setSpritePattern(sRight, debrisPatterns[cycle2 % 3]);

				WORD debX = contactX - 1;
				WORD debY = contactY - 2;
				if (dir == ARROW_DIR_DOWN) {
					debX += (3 + spread2);
					debY -= lift2;
				} else if (dir == ARROW_DIR_UP) {
					debX += (3 + spread2);
					debY += lift2;
				} else if (dir == ARROW_DIR_RIGHT) {
					debX -= lift2;
					debY -= (3 + spread2);
				} else if (dir == ARROW_DIR_LEFT) {
					debX += lift2;
					debY -= (3 + spread2);
				} else if (dir == ARROW_DIR_DOWN_LEFT) {
					debX += (2 + spread2);
					debY -= (2 + spread2);
				} else if (dir == ARROW_DIR_UP_LEFT) {
					debX += (2 + spread2);
					debY += (2 + spread2);
				} else if (dir == ARROW_DIR_DOWN_RIGHT) {
					debX -= (2 + spread2);
					debY -= (2 + spread2);
				} else if (dir == ARROW_DIR_UP_RIGHT) {
					debX -= (2 + spread2);
					debY += (2 + spread2);
				}
				MoveSprite(vp, &damageSimpleSprites[sRight], debX, debY);
			}

			continue;
		}

		/* 3 interleaved arrows flying from shield towards the target tile:
		 * - Arrow 0: left corner (if vertical flight) or upper corner (if horizontal flight)
		 * - Arrow 1: center of shield
		 * - Arrow 2: right corner (if vertical flight) or lower corner (if horizontal flight)
		 * Speed is 1 pixel per frame (half of previous 2 px/frame).
		 */
		for (int i = 0; i < 3; i++) {
			int sIdx = baseSprite + i;
			if (!damageSpriteAllocated[sIdx]) continue;

			setSpriteArrowPattern(sIdx, dir);

			WORD spacing = totalDist / 3;
			WORD offset = (arrowAnimStep + i * spacing) % totalDist;

			/* Perpendicular offsets: -3 (left/upper), 0 (center), +3 (right/lower) */
			WORD perp = (i == 0) ? -3 : ((i == 2) ? 3 : 0);

			WORD curX, curY;

			if (dir == ARROW_DIR_DOWN) {
				curX = startX + perp;
				curY = startY + offset;
			} else if (dir == ARROW_DIR_UP) {
				curX = startX + perp;
				curY = startY - offset;
			} else if (dir == ARROW_DIR_RIGHT) {
				curX = startX + offset;
				curY = startY + perp;
			} else if (dir == ARROW_DIR_LEFT) {
				curX = startX - offset;
				curY = startY + perp;
			} else {
				/* Diagonal arrows: interpolate smoothly along the ray vector */
				WORD diagX = startX + (offset * deltaX) / totalDist;
				WORD diagY = startY + (offset * deltaY) / totalDist;

				if (dir == ARROW_DIR_DOWN_LEFT || dir == ARROW_DIR_UP_RIGHT) {
					curX = diagX + perp;
					curY = diagY + perp;
				} else {
					curX = diagX - perp;
					curY = diagY + perp;
				}
			}

			MoveSprite(vp, &damageSimpleSprites[sIdx], curX, curY);
		}
	}
}

/* ========================================================================= */
/* PHASE 3: CASTLE DEMOLITION FLYING DEBRIS HARDWARE SPRITE SYSTEM           */
/* ========================================================================= */

#define NUM_DEBRIS_PARTICLES 6

typedef enum {
	DEBRIS_NONE = 0,
	DEBRIS_MERLON,
	DEBRIS_BOULDER,
	DEBRIS_BRICK,
	DEBRIS_CHIP,
	DEBRIS_CINDER
} DebrisType;

struct CastleDebris {
	LONG posX;     /* Fixed point 24.8 (value >> 8 = screen pixel; 32-bit so X/Y >= 128 never wrap!) */
	LONG posY;     /* Fixed point 24.8 */
	WORD velX;     /* Fixed point 8.8 velocity */
	WORD velY;     /* Fixed point 8.8 velocity */
	WORD gravity;  /* Fixed point 8.8 acceleration */
	WORD groundY;  /* Ground level in screen pixels for bounce */
	UBYTE lifetime;/* Frames remaining */
	UBYTE age;     /* Frames elapsed */
	UBYTE rotFrame;/* Rotation index (0..3) */
	UBYTE rotSpeed;/* Frames per rotation step */
	UBYTE bounces; /* Number of bounces performed */
	DebrisType type;
};

static struct CastleDebris castleDebris[NUM_DEBRIS_PARTICLES];
static BOOL debrisHidden[NUM_DEBRIS_PARTICLES];
static UBYTE debrisLoadedKey[NUM_DEBRIS_PARTICLES];

/* Tumbling Merlon (6x8 notched battlement fragment, 4-frame tumble) */
static const UWORD merlonP0[4][8] = {
	{ 0x9000, 0x9000, 0xf000, 0xf000, 0xf000, 0xf000, 0x7000, 0x0000 }, /* Frame 0 (Highlight plane 0) */
	{ 0x1800, 0x3c00, 0x7e00, 0x7e00, 0x3c00, 0x1800, 0x0000, 0x0000 }, /* Frame 1 (45 deg) */
	{ 0x0000, 0x6600, 0xff00, 0xff00, 0x7e00, 0x0000, 0x0000, 0x0000 }, /* Frame 2 (90 deg) */
	{ 0x0000, 0x1800, 0x3c00, 0x7e00, 0x7e00, 0x3c00, 0x1800, 0x0000 }  /* Frame 3 (135 deg) */
};
static const UWORD merlonP1[4][8] = {
	{ 0x8000, 0x8000, 0xe000, 0xe000, 0xe000, 0x6000, 0x2000, 0x0000 }, /* Shadow plane 1 */
	{ 0x0800, 0x1c00, 0x3e00, 0x3e00, 0x1c00, 0x0800, 0x0000, 0x0000 },
	{ 0x0000, 0x4400, 0xee00, 0xee00, 0x4400, 0x0000, 0x0000, 0x0000 },
	{ 0x0000, 0x0800, 0x1c00, 0x3e00, 0x3e00, 0x1c00, 0x0800, 0x0000 }
};

/* Heavy Boulder (5x5) */
static const UWORD boulderP0[8] = {
	0x0000, 0x3800, 0x7c00, 0xfe00, 0x7c00, 0x3800, 0x0000, 0x0000
};
static const UWORD boulderP1[8] = {
	0x0000, 0x1800, 0x3800, 0x7c00, 0x3800, 0x1800, 0x0000, 0x0000
};

/* Split Stone Brick / Masonry (6x4) */
static const UWORD brickP0[8] = {
	0x0000, 0x7c00, 0xfe00, 0xfe00, 0x3800, 0x0000, 0x0000, 0x0000
};
static const UWORD brickP1[8] = {
	0x0000, 0x3c00, 0x7e00, 0x7e00, 0x1800, 0x0000, 0x0000, 0x0000
};

/* Cinder / Flaming Ember (3x3 fiery core) */
static const UWORD cinderP0[8] = {
	0x0000, 0x2000, 0x7000, 0x2000, 0x0000, 0x0000, 0x0000, 0x0000
};
static const UWORD cinderP1[8] = {
	0x0000, 0x2000, 0x7000, 0x2000, 0x0000, 0x0000, 0x0000, 0x0000
};

/* Small Rock Chip (2x2) */
static const UWORD chipP0[8] = {
	0x0000, 0x6000, 0x6000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
};
static const UWORD chipP1[8] = {
	0x0000, 0x2000, 0x2000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
};

static void setDebrisSpritePattern(int spriteIdx, const UWORD p0[8], const UWORD p1[8]) {
	if (spriteIdx < 0 || spriteIdx >= NUM_DAMAGE_SPRITES || !damageSpriteData[spriteIdx]) return;
	damageSpriteHidden[spriteIdx] = FALSE;
	UWORD *data = damageSpriteData[spriteIdx];
	for (int line = 0; line < 8; line++) {
		data[2 + line * 2]     = p0 ? p0[line] : 0;
		data[2 + line * 2 + 1] = p1 ? p1[line] : 0;
	}
}

void hideCastleDebris(void) {
	for (int i = 0; i < NUM_DEBRIS_PARTICLES; i++) {
		castleDebris[i].lifetime = 0;
		debrisHidden[i] = TRUE;
		debrisLoadedKey[i] = 0xFF;
		hideArrowSprite(i);
	}
	castleDebrisActive = FALSE;
}

BOOL isCastleDebrisActive(void) {
	return castleDebrisActive;
}

void triggerCastleDebris(short castleNum, short phase) {
	if (castleNum < 0 || castleNum > 3 || phase < 0 || phase > 2 || !vp) return;

	castleDebrisActive = TRUE;
	for (int i = 0; i < NUM_DEBRIS_PARTICLES; i++) {
		debrisHidden[i] = FALSE;
		debrisLoadedKey[i] = 0xFF;
	}

	/* Determine direction multiplier based on castle quadrant */
	WORD dirX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 1 : -1;
	WORD dirY = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) ? -1 : 1;
	WORD groundY = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) ? 240 : 96;

	WORD originX = 0, originY = 0;

	if (castleNum == CASTLE_LOWER_LEFT) {
		if (phase == 0)      { originX = 24; originY = 224; }
		else if (phase == 1) { originX = 48; originY = 176; }
		else                 { originX = 32; originY = 196; }
	} else if (castleNum == CASTLE_LOWER_RIGHT) {
		if (phase == 0)      { originX = 296; originY = 224; }
		else if (phase == 1) { originX = 272; originY = 176; }
		else                 { originX = 288; originY = 196; }
	} else if (castleNum == CASTLE_UPPER_LEFT) {
		if (phase == 0)      { originX = 24; originY = 16; }
		else if (phase == 1) { originX = 48; originY = 32; }
		else                 { originX = 32; originY = 24; }
	} else { /* CASTLE_UPPER_RIGHT */
		if (phase == 0)      { originX = 296; originY = 16; }
		else if (phase == 1) { originX = 272; originY = 32; }
		else                 { originX = 288; originY = 24; }
	}

	if (phase == 0) {
		/* STAGE 0: Throne Detonation (4 flaming embers & wood splinters) */
		/* Particle 0 */
		castleDebris[0].posX = originX << 8;
		castleDebris[0].posY = originY << 8;
		castleDebris[0].velX = dirX * 614;  /* 2.4 px/f */
		castleDebris[0].velY = dirY * 972;  /* 3.8 px/f */
		castleDebris[0].gravity = (dirY < 0) ? 36 : 28;
		castleDebris[0].groundY = groundY;
		castleDebris[0].lifetime = 22;
		castleDebris[0].age = 0;
		castleDebris[0].rotFrame = 0;
		castleDebris[0].rotSpeed = 3;
		castleDebris[0].bounces = 0;
		castleDebris[0].type = DEBRIS_CINDER;

		/* Particle 1 */
		castleDebris[1].posX = (originX + dirX * 4) << 8;
		castleDebris[1].posY = (originY + 2) << 8;
		castleDebris[1].velX = dirX * 460;  /* 1.8 px/f */
		castleDebris[1].velY = dirY * 1075; /* 4.2 px/f */
		castleDebris[1].gravity = (dirY < 0) ? 36 : 28;
		castleDebris[1].groundY = groundY;
		castleDebris[1].lifetime = 26;
		castleDebris[1].age = 0;
		castleDebris[1].rotFrame = 1;
		castleDebris[1].rotSpeed = 4;
		castleDebris[1].bounces = 0;
		castleDebris[1].type = DEBRIS_CINDER;

		/* Particle 2 */
		castleDebris[2].posX = (originX + dirX * 10) << 8;
		castleDebris[2].posY = (originY + 6) << 8;
		castleDebris[2].velX = dirX * 768;  /* 3.0 px/f */
		castleDebris[2].velY = dirY * 665;  /* 2.6 px/f */
		castleDebris[2].gravity = (dirY < 0) ? 36 : 28;
		castleDebris[2].groundY = groundY;
		castleDebris[2].lifetime = 20;
		castleDebris[2].age = 0;
		castleDebris[2].rotFrame = 2;
		castleDebris[2].rotSpeed = 3;
		castleDebris[2].bounces = 0;
		castleDebris[2].type = DEBRIS_CINDER;

		/* Particle 3 */
		castleDebris[3].posX = (originX - dirX * 8) << 8;
		castleDebris[3].posY = (originY - 4) << 8;
		castleDebris[3].velX = dirX * 307;  /* 1.2 px/f */
		castleDebris[3].velY = dirY * 768;  /* 3.0 px/f */
		castleDebris[3].gravity = (dirY < 0) ? 36 : 28;
		castleDebris[3].groundY = groundY;
		castleDebris[3].lifetime = 18;
		castleDebris[3].age = 0;
		castleDebris[3].rotFrame = 3;
		castleDebris[3].rotSpeed = 5;
		castleDebris[3].bounces = 0;
		castleDebris[3].type = DEBRIS_CHIP;

		/* Particles 4 and 5 idle in stage 0 */
		castleDebris[4].lifetime = 0; hideArrowSprite(4);
		castleDebris[5].lifetime = 0; hideArrowSprite(5);
	}
	else if (phase == 1) {
		/* STAGE 1: Wall Breach & Merlon Catapult (6 simultaneous projectiles) */
		/* Particle 0: Tumbling Merlon Pinnacle (sheared off battlement corner) */
		castleDebris[0].posX = (originX + dirX * 6) << 8;
		castleDebris[0].posY = (originY + 4) << 8;
		castleDebris[0].velX = dirX * 614;  /* 2.4 px/f */
		castleDebris[0].velY = dirY * 1152; /* 4.5 px/f */
		castleDebris[0].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[0].groundY = groundY;
		castleDebris[0].lifetime = 48;
		castleDebris[0].age = 0;
		castleDebris[0].rotFrame = 0;
		castleDebris[0].rotSpeed = 4;       /* Rotates every 4 frames */
		castleDebris[0].bounces = 0;
		castleDebris[0].type = DEBRIS_MERLON;

		/* Particle 1: Heavy Boulder */
		castleDebris[1].posX = (originX + dirX * 16) << 8;
		castleDebris[1].posY = (originY + 10) << 8;
		castleDebris[1].velX = dirX * 921;  /* 3.6 px/f */
		castleDebris[1].velY = dirY * 819;  /* 3.2 px/f */
		castleDebris[1].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[1].groundY = groundY;
		castleDebris[1].lifetime = 42;
		castleDebris[1].age = 0;
		castleDebris[1].rotFrame = 0;
		castleDebris[1].rotSpeed = 6;
		castleDebris[1].bounces = 0;
		castleDebris[1].type = DEBRIS_BOULDER;

		/* Particle 2: High Arcing Split Brick */
		castleDebris[2].posX = originX << 8;
		castleDebris[2].posY = (originY - 4) << 8;
		castleDebris[2].velX = dirX * 384;  /* 1.5 px/f */
		castleDebris[2].velY = dirY * 1280; /* 5.0 px/f */
		castleDebris[2].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[2].groundY = groundY;
		castleDebris[2].lifetime = 50;
		castleDebris[2].age = 0;
		castleDebris[2].rotFrame = 1;
		castleDebris[2].rotSpeed = 3;
		castleDebris[2].bounces = 0;
		castleDebris[2].type = DEBRIS_BRICK;

		/* Particle 3: Fast Rock Chip spraying into arena */
		castleDebris[3].posX = (originX + dirX * 20) << 8;
		castleDebris[3].posY = (originY + 2) << 8;
		castleDebris[3].velX = dirX * 1228; /* 4.8 px/f */
		castleDebris[3].velY = dirY * 665;  /* 2.6 px/f */
		castleDebris[3].gravity = (dirY < 0) ? 48 : 36;
		castleDebris[3].groundY = groundY;
		castleDebris[3].lifetime = 34;
		castleDebris[3].age = 0;
		castleDebris[3].rotFrame = 0;
		castleDebris[3].rotSpeed = 2;
		castleDebris[3].bounces = 0;
		castleDebris[3].type = DEBRIS_CHIP;

		/* Particle 4: Medium Rock Chip */
		castleDebris[4].posX = (originX + dirX * 24) << 8;
		castleDebris[4].posY = (originY + 8) << 8;
		castleDebris[4].velX = dirX * 1024; /* 4.0 px/f */
		castleDebris[4].velY = dirY * 410;  /* 1.6 px/f */
		castleDebris[4].gravity = (dirY < 0) ? 48 : 36;
		castleDebris[4].groundY = groundY;
		castleDebris[4].lifetime = 32;
		castleDebris[4].age = 0;
		castleDebris[4].rotFrame = 2;
		castleDebris[4].rotSpeed = 3;
		castleDebris[4].bounces = 0;
		castleDebris[4].type = DEBRIS_CHIP;

		/* Particle 5: Blazing Ember Shard */
		castleDebris[5].posX = (originX + dirX * 4) << 8;
		castleDebris[5].posY = (originY + 12) << 8;
		castleDebris[5].velX = dirX * 716;  /* 2.8 px/f */
		castleDebris[5].velY = dirY * 512;  /* 2.0 px/f */
		castleDebris[5].gravity = (dirY < 0) ? 36 : 28;
		castleDebris[5].groundY = groundY;
		castleDebris[5].lifetime = 38;
		castleDebris[5].age = 0;
		castleDebris[5].rotFrame = 0;
		castleDebris[5].rotSpeed = 4;
		castleDebris[5].bounces = 0;
		castleDebris[5].type = DEBRIS_CINDER;
	}
	else if (phase == 2) {
		/* STAGE 2: Curtain Wall Collapse (heavy rolling masonry & foundation blocks) */
		castleDebris[0].posX = originX << 8;
		castleDebris[0].posY = (originY - 4) << 8;
		castleDebris[0].velX = dirX * 563;  /* 2.2 px/f */
		castleDebris[0].velY = dirY * 870;  /* 3.4 px/f */
		castleDebris[0].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[0].groundY = groundY;
		castleDebris[0].lifetime = 40;
		castleDebris[0].age = 0;
		castleDebris[0].rotFrame = 0;
		castleDebris[0].rotSpeed = 5;
		castleDebris[0].bounces = 0;
		castleDebris[0].type = DEBRIS_BOULDER;

		castleDebris[1].posX = (originX + dirX * 10) << 8;
		castleDebris[1].posY = (originY + 4) << 8;
		castleDebris[1].velX = dirX * 768;  /* 3.0 px/f */
		castleDebris[1].velY = dirY * 563;  /* 2.2 px/f */
		castleDebris[1].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[1].groundY = groundY;
		castleDebris[1].lifetime = 36;
		castleDebris[1].age = 0;
		castleDebris[1].rotFrame = 1;
		castleDebris[1].rotSpeed = 4;
		castleDebris[1].bounces = 0;
		castleDebris[1].type = DEBRIS_BRICK;

		castleDebris[2].posX = (originX - dirX * 4) << 8;
		castleDebris[2].posY = (originY - 8) << 8;
		castleDebris[2].velX = dirX * 358;  /* 1.4 px/f */
		castleDebris[2].velY = dirY * 1024; /* 4.0 px/f */
		castleDebris[2].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[2].groundY = groundY;
		castleDebris[2].lifetime = 38;
		castleDebris[2].age = 0;
		castleDebris[2].rotFrame = 2;
		castleDebris[2].rotSpeed = 3;
		castleDebris[2].bounces = 0;
		castleDebris[2].type = DEBRIS_BRICK;

		castleDebris[3].posX = (originX + dirX * 16) << 8;
		castleDebris[3].posY = (originY + 12) << 8;
		castleDebris[3].velX = dirX * 972;  /* 3.8 px/f */
		castleDebris[3].velY = dirY * 384;  /* 1.5 px/f */
		castleDebris[3].gravity = (dirY < 0) ? 56 : 40;
		castleDebris[3].groundY = groundY;
		castleDebris[3].lifetime = 32;
		castleDebris[3].age = 0;
		castleDebris[3].rotFrame = 0;
		castleDebris[3].rotSpeed = 4;
		castleDebris[3].bounces = 0;
		castleDebris[3].type = DEBRIS_BOULDER;

		/* Small chips */
		castleDebris[4].posX = (originX + dirX * 4) << 8;
		castleDebris[4].posY = originY << 8;
		castleDebris[4].velX = dirX * 614;  /* 2.4 px/f */
		castleDebris[4].velY = dirY * 614;  /* 2.4 px/f */
		castleDebris[4].gravity = (dirY < 0) ? 48 : 36;
		castleDebris[4].groundY = groundY;
		castleDebris[4].lifetime = 26;
		castleDebris[4].age = 0;
		castleDebris[4].rotFrame = 3;
		castleDebris[4].rotSpeed = 3;
		castleDebris[4].bounces = 0;
		castleDebris[4].type = DEBRIS_CHIP;

		castleDebris[5].lifetime = 0; hideArrowSprite(5);
	}
}

/**
 * Spawns a single radial shrapnel particle at (tileX, tileY) flying outward
 * along the shockwave normal from (originX, originY). Picks an idle sprite
 * slot first, or recycles the oldest particle when all 6 hardware sprites are busy.
 */
void spawnShockwaveShrapnel(short castleNum, WORD tileX, WORD tileY, WORD originX, WORD originY) {
	if (castleNum < 0 || castleNum > 3 || !vp) return;

	castleDebrisActive = TRUE;

	static UBYTE nextDebrisSeed = 0;
	nextDebrisSeed++;

	int slot = -1;
	UBYTE oldestAge = 0;
	int oldestSlot = 0;

	for (int i = 0; i < NUM_DEBRIS_PARTICLES; i++) {
		if (castleDebris[i].lifetime == 0) {
			slot = i;
			break;
		}
		if (castleDebris[i].age >= oldestAge) {
			oldestAge = castleDebris[i].age;
			oldestSlot = i;
		}
	}
	if (slot < 0) slot = oldestSlot;

	WORD dx = tileX - originX;
	WORD dy = tileY - originY;
	WORD absDx = (dx < 0) ? -dx : dx;
	WORD absDy = (dy < 0) ? -dy : dy;
	WORD maxD = (absDx > absDy) ? absDx : absDy;
	if (maxD < 4) {
		dx = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 16 : -16;
		dy = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) ? -16 : 16;
		maxD = 16;
	}

	/* Integer radial speed: 3.0 to 4.5 px/frame in 8.8 fixed point (16-bit divs.w, zero __divsi3) */
	WORD speed16 = (WORD)(48 + ((nextDebrisSeed & 3) * 6)); /* 768..1056 >> 4 */
	WORD vx = (WORD)(((WORD)(dx * speed16) / maxD) << 4);
	WORD vy = (WORD)(((WORD)(dy * speed16) / maxD) << 4);

	/* Slight upward lift so shrapnel arcs cleanly before falling */
	vy -= 140;

	WORD groundY = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT)
		? (WORD)(resolutionY - 14) : 104;

	struct CastleDebris *p = &castleDebris[slot];
	p->posX = (LONG)tileX << 8;
	p->posY = (LONG)tileY << 8;
	p->velX = vx;
	p->velY = vy;
	p->gravity = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) ? 46 : 34;
	p->groundY = groundY;
	p->lifetime = 32 + ((nextDebrisSeed & 3) * 5);
	p->age = 0;
	p->rotFrame = nextDebrisSeed & 3;
	p->rotSpeed = 3 + (nextDebrisSeed & 1);
	p->bounces = 0;

	switch (nextDebrisSeed & 3) {
		case 0: p->type = DEBRIS_MERLON;  break;
		case 1: p->type = DEBRIS_BOULDER; break;
		case 2: p->type = DEBRIS_BRICK;   break;
		default: p->type = DEBRIS_CINDER; break;
	}
	debrisHidden[slot] = FALSE;
	debrisLoadedKey[slot] = 0xFF;
}

void updateCastleDebris(void) {
	if (!vp || !castleDebrisActive) return;

	BOOL anyAlive = FALSE;

	for (int i = 0; i < NUM_DEBRIS_PARTICLES; i++) {
		struct CastleDebris *p = &castleDebris[i];
		if (p->lifetime == 0) {
			if (!debrisHidden[i]) {
				hideArrowSprite(i);
				debrisHidden[i] = TRUE;
				debrisLoadedKey[i] = 0xFF;
			}
			continue;
		}

		p->lifetime--;
		p->age++;
		anyAlive = TRUE;

		/* Apply gravity and velocity */
		p->velY += p->gravity;
		p->velX -= (p->velX >> 6); /* Gentle air drag */
		p->posX += p->velX;
		p->posY += p->velY;

		/* Convert fixed 24.8 to screen pixel coordinates */
		WORD scrX = (WORD)(p->posX >> 8);
		WORD scrY = (WORD)(p->posY >> 8);

		/* Ground bounce */
		if (scrY >= p->groundY && p->velY > 0 && p->bounces < 2) {
			scrY = p->groundY;
			p->posY = (LONG)scrY << 8;
			p->velY = -(p->velY >> 1) + (p->velY >> 3); /* Inelastic bounce (~37.5%) */
			p->velX -= (p->velX >> 2);                   /* Friction loss on ground */
			p->bounces++;
		}

		/* Screen boundary cull: keep coordinates >= 0 so Kickstart 1.3 MoveSprite()
		 * never underflows sprite VSTART/VSTOP control words (which causes vertical streaks). */
		if (scrX < 0 || scrX > 304 || scrY < 0 || scrY >= resolutionY - 8) {
			p->lifetime = 0;
			hideArrowSprite(i);
			debrisHidden[i] = TRUE;
			debrisLoadedKey[i] = 0xFF;
			continue;
		}

		/* Rotation step (fast bitmask instead of 68000 division) */
		if (p->type == DEBRIS_MERLON && (p->age & 3) == 0) {
			p->rotFrame = (p->rotFrame + 1) & 3;
		}

		/* Only rewrite Chip RAM sprite pattern when type or rotation frame changes */
		UBYTE key = (UBYTE)((p->type << 2) | (p->type == DEBRIS_MERLON ? p->rotFrame : 0));
		if (key != debrisLoadedKey[i]) {
			debrisLoadedKey[i] = key;
			switch (p->type) {
			case DEBRIS_MERLON:
				setDebrisSpritePattern(i, merlonP0[p->rotFrame], merlonP1[p->rotFrame]);
				break;
			case DEBRIS_BOULDER:
				setDebrisSpritePattern(i, boulderP0, boulderP1);
				break;
			case DEBRIS_BRICK:
				setDebrisSpritePattern(i, brickP0, brickP1);
				break;
			case DEBRIS_CINDER:
				setDebrisSpritePattern(i, cinderP0, cinderP1);
				break;
			case DEBRIS_CHIP:
			default:
				setDebrisSpritePattern(i, chipP0, chipP1);
				break;
			}
		}

		/* Position hardware sprite at subpixel-rounded screen location */
		MoveSprite(vp, &damageSimpleSprites[i], scrX, scrY);
	}

	if (!anyAlive) {
		castleDebrisActive = FALSE;
		hideCastleDebris();
	}
}