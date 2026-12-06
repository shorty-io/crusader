#include <proto/graphics.h>
#include <clib/exec_protos.h>
#include <string.h>
#include "ball.h"
#include "title.h"
#include "castle.h"
#include "system.h"
#include "sfx.h"
#include "tiles.h"
#include "bob.h"
#include "debug.h"
#include "asset_loader.h"
#include "tile_damage_masks.h"

struct Ball ball[NUMBER_OF_BALLS];
short ballinplay = 0;

const struct FireballHeadOffset fireballHeadCenter[8] = {
	{ 14,  4 }, /* DIR_UP */
	{ 22,  5 }, /* DIR_UP_RIGHT */
	{ 27, 14 }, /* DIR_RIGHT */
	{ 26, 22 }, /* DIR_DOWN_RIGHT */
	{ 17, 27 }, /* DIR_DOWN */
	{  9, 26 }, /* DIR_DOWN_LEFT */
	{  5, 17 }, /* DIR_LEFT */
	{  6,  9 }  /* DIR_UP_LEFT */
};

void startBombanimation(struct Ball *ball) {
	changeBallToImage(ball, ball->bomb[0]);
	ball->bombflag = 1;
	ball->bombAniCounter = 0;
}

BOOL ballHoldByCastle(short castle) {
	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		if(ball[i].hold == castle) {
			return TRUE;
		}
	}
	return FALSE;
}

void boundaryReflect(struct Ball *ball) {
	checkArenaBoundaryCollision(ball);
}


static BOOL isSolidTileAt(int col, int row) {
	int maxCols = resolutionX / 16;
	int maxRows = resolutionY / 16;
	if (col < 0 || col >= maxCols || row < 0 || row >= maxRows) {
		return TRUE;
	}
	return (playFieldTiles[row][col].health > 0);
}

void hitReflect(struct Ball *ball) {
	if (!ball) return;
	ball->release = 0;
	ball->collisionDelay = 4;

	Tile *tile = ball->hitTile;
	WORD tileCenterX = tile ? (tile->x + 8) : (ball->posX + 16);
	WORD tileCenterY = tile ? (tile->y + 8) : (ball->posY + 16);

	short inVx = ball->lastVelocityX;
	short inVy = ball->lastVelocityY;

	/* Fallback if prior velocity was unrecorded */
	if (inVx == 0 && inVy == 0) {
		inVx = (tileCenterX < resolutionX / 2) ? BALLSPEED : -BALLSPEED;
		inVy = (tileCenterY < resolutionY / 2) ? BALLSPEED : -BALLSPEED;
	}

	/* Use actual directional fireball head center instead of generic 16,16 BOB center */
	WORD headOffX = 16;
	WORD headOffY = 16;
	if (ball->bombflag == 0 && (inVx != 0 || inVy != 0)) {
		BallDirection inDir = getDirectionFromVelocity(inVx, inVy);
		if (inDir >= 0 && inDir < 8) {
			headOffX = fireballHeadCenter[inDir].x;
			headOffY = fireballHeadCenter[inDir].y;
		}
	}
	WORD ballCenterX = ball->posX + headOffX;
	WORD ballCenterY = ball->posY + headOffY;

	WORD diffX = ballCenterX - tileCenterX;
	WORD diffY = ballCenterY - tileCenterY;
	WORD absDiffX = (diffX < 0) ? -diffX : diffX;
	WORD absDiffY = (diffY < 0) ? -diffY : diffY;

	short outVx = inVx;
	short outVy = inVy;

	if (inVx != 0 && inVy != 0) {
		/* Check which faces of the hit tile are actually exposed to the incoming ball
		 * so we never bounce off an interior seam between two adjacent wall bricks. */
		BOOL horizExposed = TRUE;
		BOOL vertExposed = TRUE;
		if (tile) {
			int tx = tile->x / 16;
			int ty = tile->y / 16;
			int stepX = (inVx > 0) ? 1 : -1;
			int stepY = (inVy > 0) ? 1 : -1;
			horizExposed = !isSolidTileAt(tx, ty - stepY);
			vertExposed  = !isSolidTileAt(tx - stepX, ty);
		}

		if (horizExposed && !vertExposed) {
			outVy = -inVy;
			outVx = inVx;
		} else if (vertExposed && !horizExposed) {
			outVx = -inVx;
			outVy = inVy;
		} else if (!horizExposed && !vertExposed) {
			/* Inner corner pocket: bounce straight back out */
			outVx = -inVx;
			outVy = -inVy;
		} else {
			/* Both faces exposed (outer corner / isolated brick): use head offset */
			if (absDiffY > absDiffX) {
				outVy = -inVy;
				outVx = inVx;
			} else if (absDiffX > absDiffY) {
				outVx = -inVx;
				outVy = inVy;
			} else {
				/* Exact 45-degree corner hit: reflect cleanly outward */
				outVx = -inVx;
				outVy = -inVy;
			}
		}

		/* Never allow a wall reflection to send the ball deeper toward that castle's sanctum */
		if (tile) {
			BOOL inwardX = (tileCenterX >= resolutionX / 2) ? (outVx > 0) : (outVx < 0);
			BOOL inwardY = (tileCenterY >= resolutionY / 2) ? (outVy > 0) : (outVy < 0);
			if (inwardX && inwardY) {
				/* Flip the other axis instead so the ball deflects away from the castle */
				if (outVx != inVx) {
					outVx = inVx;
					outVy = -inVy;
				} else {
					outVy = inVy;
					outVx = -inVx;
				}
				inwardX = (tileCenterX >= resolutionX / 2) ? (outVx > 0) : (outVx < 0);
				inwardY = (tileCenterY >= resolutionY / 2) ? (outVy > 0) : (outVy < 0);
				if (inwardX && inwardY) {
					outVx = -inVx;
					outVy = -inVy;
				}
			}
		}
	} else if (inVx == 0 && inVy != 0) {
		/* Incoming straight vertical ball hitting horizontal wall */
		outVy = -inVy;
		if (absDiffX > 3) {
			outVx = (diffX > 0) ? BALLSPEED : -BALLSPEED;
		} else {
			outVx = 0;
		}
	} else if (inVy == 0 && inVx != 0) {
		/* Incoming straight horizontal ball hitting vertical wall */
		outVx = -inVx;
		if (absDiffY > 3) {
			outVy = (diffY > 0) ? BALLSPEED : -BALLSPEED;
		} else {
			outVy = 0;
		}
	} else {
		/* Failsafe: reflect towards arena center */
		outVx = (tileCenterX < resolutionX / 2) ? BALLSPEED : -BALLSPEED;
		outVy = (tileCenterY < resolutionY / 2) ? BALLSPEED : -BALLSPEED;
	}

	BallDirection newDir = getDirectionFromVelocity(outVx, outVy);
	changeBallTo(ball, newDir);

	ball->hitTile = NULL;
}


void reflectUpwards(struct Ball *ball, short collisionDelay) {
	if (!ball) return;
	short vx = ball->velocityX;
	short vy = -BALLSPEED;
	if (vx == 0) {
		vx = (ball->posX < resolutionX / 2) ? BALLSPEED : -BALLSPEED;
	}
	changeBallTo(ball, getDirectionFromVelocity(vx, vy));
	ball->collisionDelay = collisionDelay;
}

void reflectDownwards(struct Ball *ball, short collisionDelay) {
	if (!ball) return;
	short vx = ball->velocityX;
	short vy = BALLSPEED;
	if (vx == 0) {
		vx = (ball->posX < resolutionX / 2) ? BALLSPEED : -BALLSPEED;
	}
	changeBallTo(ball, getDirectionFromVelocity(vx, vy));
	ball->collisionDelay = collisionDelay;
}

void reflectRightwards(struct Ball *ball, short collisionDelay) {
	if (!ball) return;
	short vx = BALLSPEED;
	short vy = ball->velocityY;
	if (vy == 0) {
		vy = (ball->posY < resolutionY / 2) ? BALLSPEED : -BALLSPEED;
	}
	changeBallTo(ball, getDirectionFromVelocity(vx, vy));
	ball->collisionDelay = collisionDelay;
}

void reflectLeftwards(struct Ball *ball, short collisionDelay) {
	if (!ball) return;
	short vx = -BALLSPEED;
	short vy = ball->velocityY;
	if (vy == 0) {
		vy = (ball->posY < resolutionY / 2) ? BALLSPEED : -BALLSPEED;
	}
	changeBallTo(ball, getDirectionFromVelocity(vx, vy));
	ball->collisionDelay = collisionDelay;
}

/**
 * Pixel-perfect background collision test between the ball BOB and playfield tiles.
 * Tests the leading-edge transparency mask of the fireball against the 16x16 tile's
 * solid pixels, taking dynamic stone erosion damage masks into account.
 */
Tile *checkForPixelBackgroundCollision(struct Ball *ball) {
	if (!ball || ball->hold != CASTLE_NONE || !ball->bob || !ball->bob->sourceMask) {
		return NULL;
	}

	short vx = ball->velocityX;
	short vy = ball->velocityY;
	if (vx == 0 && vy == 0) {
		return NULL;
	}

	int maxCols = resolutionX / 16;
	int maxRows = resolutionY / 16;

	int leftTile   = ball->posX / 16;
	int rightTile  = (ball->posX + BALL_WIDTH - 1) / 16;
	int topTile    = ball->posY / 16;
	int bottomTile = (ball->posY + BALL_HEIGHT - 1) / 16;

	if (leftTile < 0) leftTile = 0;
	if (rightTile >= maxCols) rightTile = maxCols - 1;
	if (topTile < 0) topTile = 0;
	if (bottomTile >= maxRows) bottomTile = maxRows - 1;

	Tile *bestTile = NULL;
	LONG maxLead = 0;

	const UWORD *bMaskBase = (const UWORD *)ball->bob->sourceMask;
	WORD bWordWidth = ball->bob->wordWidth;

	for (int ty = topTile; ty <= bottomTile; ty++) {
		for (int tx = leftTile; tx <= rightTile; tx++) {
			Tile *tile = &playFieldTiles[ty][tx];
			if (tile->health <= 0 || tile->description.collisionArea.maxX <= 0) {
				continue;
			}

			int stage = MAX_TILE_HEALTH - tile->health;
			if (stage < 1) stage = 1;
			if (stage > 20) stage = 20;
			UBYTE dir = (tile->damageDir < 4) ? tile->damageDir : 0;
			BOOL isDamaged = (tile->health < MAX_TILE_HEALTH);

			/* Bounding intersection between 32x32 ball and 16x16 tile */
			WORD xStart = (ball->posX > tile->x) ? ball->posX : tile->x;
			WORD xEnd   = (ball->posX + BALL_WIDTH < tile->x + 16) ? (ball->posX + BALL_WIDTH) : (tile->x + 16);
			WORD yStart = (ball->posY > tile->y) ? ball->posY : tile->y;
			WORD yEnd   = (ball->posY + BALL_HEIGHT < tile->y + 16) ? (ball->posY + BALL_HEIGHT) : (tile->y + 16);

			if (xStart >= xEnd || yStart >= yEnd) continue;

			for (WORD y = yStart; y < yEnd; y++) {
				WORD by = y - ball->posY;
				WORD lineInTile = y - tile->y;

				UWORD tileSolid = isDamaged ? ~damageErodedMask[dir][stage][lineInTile] : 0xFFFF;
				if (tileSolid == 0) continue;

				const UWORD *bRow = bMaskBase + (by * ball->bob->depth * bWordWidth);

				for (WORD x = xStart; x < xEnd; x++) {
					WORD txLocal = x - tile->x;
					if (!(tileSolid & (0x8000 >> txLocal))) continue;

					WORD bx = x - ball->posX;
					LONG lead = (LONG)(bx - 16) * vx + (LONG)(by - 16) * vy;
					if (lead <= 0) continue;

					if (bRow[bx >> 4] & (0x8000 >> (bx & 15))) {
						if (lead > maxLead) {
							maxLead = lead;
							bestTile = tile;
						}
					}
				}
			}
		}
	}

	return bestTile;
}

Tile *checkForBackgroundCollision(struct Ball *ball) {
	if (!ball) {
		return NULL;
	}

	/* If ball is being held by a shield, skip collision detection for the ball.
	 * Fast bounding box lookup for damage-ray targeting (findTargetDamageTile / eatCastle) */
	if (ball->hold != CASTLE_NONE) {
		Box ballBox;
		ballBox.minX = ball->posX;
		ballBox.maxX = ball->posX + 16;
		ballBox.minY = ball->posY;
		ballBox.maxY = ball->posY + 16;
		return checkCollision(&ballBox);
	}

	if (pixelPerfectCollision) {
		return checkForPixelBackgroundCollision(ball);
	}

	BOOL collisionDetected = FALSE;
	Box ballBox;
	if (ball->velocityX == 0) {
		if (ball->velocityY == -BALLSPEED) {
			/**
			 * ^
			 * |
			 */
			ballBox.minX = ball->posX + 12;
			ballBox.maxX = ball->posX + 16;
			ballBox.minY = ball->posY + 2;
			ballBox.maxY = ball->posY + 8;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == BALLSPEED) {
		if (ball->velocityY == -BALLSPEED) {
			/**
			 *  -|
			 *  /
			 */
			ballBox.minX = ball->posX + 20;
			ballBox.maxX = ball->posX + 25;
			ballBox.minY = ball->posY + 3;
			ballBox.maxY = ball->posY + 8;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == BALLSPEED) {
		if (ball->velocityY == 0) {
			/**
			 *  -->
			 *
			 */
			ballBox.minX = ball->posX + 25;
			ballBox.maxX = ball->posX + 29;
			ballBox.minY = ball->posY + 12;
			ballBox.maxY = ball->posY + 16;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == BALLSPEED) {
		if (ball->velocityY == BALLSPEED) {
			/**
			 *  \|
			 *  -
			 */
			ballBox.minX = ball->posX + 24;
			ballBox.maxX = ball->posX + 28;
			ballBox.minY = ball->posY + 19;
			ballBox.maxY = ball->posY + 25;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == 0) {
		if (ball->velocityY == BALLSPEED) {
			/**
			 *  |
			 * \/
			 */
			ballBox.minX = ball->posX + 16;
			ballBox.maxX = ball->posX + 25;
			ballBox.minY = ball->posY + 26;
			ballBox.maxY = ball->posY + 29;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == -BALLSPEED) {
		if (ball->velocityY == BALLSPEED) {
			/**
			 *	 /
			 *  |/
			 */
			ballBox.minX = ball->posX + 6;
			ballBox.maxX = ball->posX + 11;
			ballBox.minY = ball->posY + 24;
			ballBox.maxY = ball->posY + 28;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == -BALLSPEED) {
		if (ball->velocityY == 0) {
			/**
			 *  <-
			 */
			ballBox.minX = ball->posX + 2;
			ballBox.maxX = ball->posX + 6;
			ballBox.minY = ball->posY + 16;
			ballBox.maxY = ball->posY + 19;
			return checkCollision(&ballBox);
		}
	}
	if (ball->velocityX == -BALLSPEED) {
		if (ball->velocityY == -BALLSPEED) {
			/**
			 *  /-
			 *   \
			 */
			ballBox.minX = ball->posX + 3;
			ballBox.maxX = ball->posX + 8;
			ballBox.minY = ball->posY + 3;
			ballBox.maxY = ball->posY + 8;
			return checkCollision(&ballBox);
		}
	}
	return NULL;
}

/**
 * Rotates bomb while flying.
 */
void rotatebomb(struct Ball *ball) {
	if(ball->stoneexplosion == 0 && ball->bombflag) {
		ball->bombAniCounter++;
		if (ball->bombAniCounter >= (NUMBER_OF_BOMB_ANIMATIONS * BOMB_ANIMATION_DELAY)) {
			ball->bombAniCounter = 0;
		}
		if ((ball->bombAniCounter % BOMB_ANIMATION_DELAY) == 0) {
			changeBallToImage(ball, ball->bomb[ball->bombAniCounter / BOMB_ANIMATION_DELAY]);
		}
	}
}


static void updateBallImage(struct Ball *ball) {
	if (ball->bombflag != 0) {
		short frame = ball->bombAniCounter / BOMB_ANIMATION_DELAY;
		if (frame < 0 || frame >= NUMBER_OF_BOMB_ANIMATIONS) {
			frame = 0;
		}
		changeBallToImage(ball, ball->bomb[frame]);
		return;
	}
	if (ball->release == 1 && ball->bombflag == 0) {
		if (ball->cycloneAniCounter < 0 || ball->cycloneAniCounter >= NUMBER_OF_CYCLONE_ANIMATIONS) {
			ball->cycloneAniCounter = 0;
		}
		changeBallToImage(ball, ball->cyclone[ball->cycloneAniCounter]);
		return;
	}
	if (ball->velocityX == 0 && ball->velocityY == -BALLSPEED) {
		changeBallToImage(ball, ball->ballUp[ball->aniCounter]);
	} else if(ball->velocityX == BALLSPEED && ball->velocityY == -BALLSPEED) {
		changeBallToImage(ball, ball->ballUpRight[ball->aniCounter]);
	} else if(ball->velocityX == BALLSPEED && ball->velocityY == 0) {
		changeBallToImage(ball, ball->ballRight[ball->aniCounter]);
	} else if(ball->velocityX == BALLSPEED && ball->velocityY == BALLSPEED) {
		changeBallToImage(ball, ball->ballDownRight[ball->aniCounter]);
	} else if(ball->velocityX == 0 && ball->velocityY == BALLSPEED) {
		changeBallToImage(ball, ball->ballDown[ball->aniCounter]);
	} else if(ball->velocityX == -BALLSPEED && ball->velocityY == BALLSPEED) {
		changeBallToImage(ball, ball->ballDownLeft[ball->aniCounter]);
	} else if(ball->velocityX == -BALLSPEED && ball->velocityY == 0) {
		changeBallToImage(ball, ball->ballLeft[ball->aniCounter]);
	} else if(ball->velocityX == -BALLSPEED && ball->velocityY == -BALLSPEED) {
		changeBallToImage(ball, ball->ballUpLeft[ball->aniCounter]);
	}
}

void changeBallTo(struct Ball *ball, BallDirection direction) {
	if (!ball) return;
	if (ball->aniCounter < 0 || ball->aniCounter >= NUMBER_OF_BALL_ANIMATIONS) {
		ball->aniCounter = 0;
	}

	if (ball->release == 0 && ball->bombflag == 0 &&
	    direction != EMPTY && ball->hold == CASTLE_NONE &&
	    (ball->velocityX != 0 || ball->velocityY != 0)) {
		BallDirection oldDir = getDirectionFromVelocity(ball->velocityX, ball->velocityY);
		if (oldDir >= 0 && oldDir < 8 && direction >= 0 && direction < 8 && oldDir != direction) {
			ball->posX += (fireballHeadCenter[oldDir].x - fireballHeadCenter[direction].x);
			ball->posY += (fireballHeadCenter[oldDir].y - fireballHeadCenter[direction].y);
			if (ball->posX < -(BALL_WIDTH - 4)) ball->posX = -(BALL_WIDTH - 4);
			if (ball->posX > resolutionX - 4) ball->posX = resolutionX - 4;
			if (ball->posY < -(BALL_HEIGHT - 4)) ball->posY = -(BALL_HEIGHT - 4);
			if (ball->posY > resolutionY - 4) ball->posY = resolutionY - 4;
		}
	}

	switch(direction) {
	case DIR_UP:
		ball->velocityX = 0;
		ball->velocityY = -BALLSPEED;
		break;
	case DIR_UP_RIGHT:
		ball->velocityX = BALLSPEED;
		ball->velocityY = -BALLSPEED;
		break;
	case DIR_RIGHT:
		ball->velocityX = BALLSPEED;
		ball->velocityY = 0;
		break;
	case DIR_DOWN_RIGHT:
		ball->velocityX = BALLSPEED;
		ball->velocityY = BALLSPEED;
		break;
	case DIR_DOWN:
		ball->velocityX = 0;
		ball->velocityY = BALLSPEED;
		break;
	case DIR_DOWN_LEFT:
		ball->velocityX = -BALLSPEED;
		ball->velocityY = BALLSPEED;
		break;
	case DIR_LEFT:
		ball->velocityX = -BALLSPEED;
		ball->velocityY = 0;
		break;
	case DIR_UP_LEFT:
		ball->velocityX = -BALLSPEED;
		ball->velocityY = -BALLSPEED;
		break;
	case EMPTY:
		ball->velocityX = 0;
		ball->velocityY = 0;
		changeBallToImage(ball, ball->empty);
		return;
	}
	updateBallImage(ball);
}

void changeBallToImage(struct Ball *ball, UBYTE *image) {
    if (ball && ball->bob && ball->chipImage) {
        if (ball->currentSourceImage == image) {
            return;
        }
        ULONG imageSize = getBobImageSize(BALL_WIDTH, BALL_HEIGHT, 5);
        WaitBlit();
        if (image) {
            CopyMem(image, ball->chipImage, imageSize);
            /* Read source from Fast/Slow RAM (image) instead of Chip RAM (chipImage) */
            generateInterleavedMask((const UWORD *)image, (UWORD *)ball->bob->sourceMask, ball->bob->wordWidth, ball->bob->height, ball->bob->depth);
        } else {
            memset(ball->chipImage, 0, imageSize);
            memset(ball->bob->sourceMask, 0, ball->bob->planeSize);
        }
        ball->currentSourceImage = image;
    }
}

void animateBall(struct Ball *ball) {
	ball->posX += ball->velocityX;
	ball->posY += ball->velocityY;

	/**** Animation throttled by delay ****/
	if (ball->bombflag == 0) {
		ball->aniDelayCounter++;
		if (ball->release == 1) {
			WORD delay = use25FpsMode ? (CYCLONE_ANIMATION_DELAY * 2) : CYCLONE_ANIMATION_DELAY;
			if (ball->aniDelayCounter >= delay) {
				ball->aniDelayCounter = 0;
				ball->cycloneAniCounter++;
				if (ball->cycloneAniCounter >= NUMBER_OF_CYCLONE_ANIMATIONS) {
					ball->cycloneAniCounter = 0;
				}
				updateBallImage(ball);
			}
		} else {
			WORD delay = use25FpsMode ? (BALL_ANIMATION_DELAY * 2) : BALL_ANIMATION_DELAY;
			if (ball->aniDelayCounter >= delay) {
				ball->aniDelayCounter = 0;
				ball->aniCounter++;
				if (ball->aniCounter >= NUMBER_OF_BALL_ANIMATIONS) {
					ball->aniCounter = 0;
				}
				updateBallImage(ball);
			}
		}
	}
	setBallPosition(ball);
}

/**
 * Syncs the local structural coordinates to the core NativeBob structure fields.
 */
void setBallPosition(struct Ball *b) {
    if (b && b->bob) {
        b->bob->x = b->posX;
        b->bob->y = b->posY;
    }
}

/**
 * Explicit positioning setter macro rule replacement.
 */
void setBallPositionTo(struct Ball *b, short x, short y) {
    if (b) {
        b->posX = x;
        b->posY = y;
        setBallPosition(b);
    }
}

#define COMPACT_BALL_FRAME_WORDS (2 * 32 * 5) /* 320 UWORDs (640 bytes, 3rd padding word stripped) */
#define EXPECTED_BALL_ANIMS_BYTES ((8 * NUMBER_OF_BALL_ANIMATIONS + NUMBER_OF_BOMB_ANIMATIONS + NUMBER_OF_CYCLONE_ANIMATIONS) * COMPACT_BALL_FRAME_WORDS * sizeof(UWORD))

static void convertCompactPlanarToInterleaved(const UWORD *src, UWORD *dst, WORD height, WORD depth) {
	if (!src || !dst) return;
	for (WORD y = 0; y < height; y++) {
		for (WORD p = 0; p < depth; p++) {
			const UWORD *srcLine = src + (p * height + y) * 2;
			*dst++ = srcLine[0];
			*dst++ = srcLine[1];
			*dst++ = 0; /* Blitter shift padding word */
		}
	}
}

static UBYTE *allocFastBuffer(ULONG size) {
	UBYTE *ptr = (UBYTE *)AllocMem(size, MEMF_FAST | MEMF_CLEAR);
	if (!ptr) {
		ptr = (UBYTE *)AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR);
	}
	return ptr;
}

BOOL initBalls(struct BitMap *explosionImage, struct RastPort *rp) {

	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		for(int j=0;j< NUMBER_OF_BALL_ANIMATIONS;j++) {
			ball[i].ballUp[j] = NULL;
			ball[i].ballUpRight[j] = NULL;
			ball[i].ballRight[j] = NULL;
			ball[i].ballDownRight[j] = NULL;
			ball[i].ballDown[j] = NULL;
			ball[i].ballDownLeft[j] = NULL;
			ball[i].ballLeft[j] = NULL;
			ball[i].ballUpLeft[j] = NULL;
		}
		for(int j=0;j<NUMBER_OF_HIT_ANIMATIONS;j++) {
			ball[i].hit[j] = NULL;
		}
		for(int j=0;j<NUMBER_OF_BOMB_ANIMATIONS;j++) {
			ball[i].bomb[j] = NULL;
		}
		for(int j=0;j<NUMBER_OF_CYCLONE_ANIMATIONS;j++) {
			ball[i].cyclone[j] = NULL;
		}
		ball[i].empty = NULL;
		ball[i].chipImage = NULL;
		ball[i].currentSourceImage = NULL;
		ball[i].posX = 320;
		ball[i].posY = 200;
		ball[i].aniCounter = 0;
		ball[i].aniDelayCounter = i;
		ball[i].bombAniCounter = 0;
		ball[i].cycloneAniCounter = 0;
		ball[i].holdold = CASTLE_NONE;
		ball[i].bob = NULL;
	}

	ULONG imageSize = getBobImageSize(BALL_WIDTH, BALL_HEIGHT, 5);

	ULONG ballAnimsSize = 0;
	UBYTE *ballAnimsBuf = loadCompressedAsset("assets/ball_anims.dat", &ballAnimsSize);
	if (!ballAnimsBuf || ballAnimsSize < EXPECTED_BALL_ANIMS_BYTES) {
		dprintf("%s: Failed to load assets/ball_anims.dat (%lu bytes)\n", __FUNCTION__, ballAnimsSize);
		freeCompressedAsset(ballAnimsBuf, ballAnimsSize);
		closeBalls();
		return FALSE;
	}

	const UWORD *animWords = (const UWORD *)ballAnimsBuf;
	const UWORD *fireballBase = animWords;
	const UWORD *bombBase = fireballBase + (8 * NUMBER_OF_BALL_ANIMATIONS * COMPACT_BALL_FRAME_WORDS);
	const UWORD *cycloneBase = bombBase + (NUMBER_OF_BOMB_ANIMATIONS * COMPACT_BALL_FRAME_WORDS);

	/**
	 * Directional fireball animation frames (loaded from disk into Fast RAM,
	 * no longer duplicated in HUNK_CODE).
	 */
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballDown[i] = allocFastBuffer(imageSize);
		if(ball[0].ballDown[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (0 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballDown[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballDown[i] = ball[0].ballDown[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballLeft[i] = allocFastBuffer(imageSize);
		if(ball[0].ballLeft[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (1 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballLeft[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballLeft[i] = ball[0].ballLeft[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballDownLeft[i] = allocFastBuffer(imageSize);
		if(ball[0].ballDownLeft[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (2 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballDownLeft[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballDownLeft[i] = ball[0].ballDownLeft[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballUpLeft[i] = allocFastBuffer(imageSize);
		if(ball[0].ballUpLeft[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (3 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballUpLeft[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballUpLeft[i] = ball[0].ballUpLeft[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballRight[i] = allocFastBuffer(imageSize);
		if(ball[0].ballRight[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (4 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballRight[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballRight[i] = ball[0].ballRight[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballDownRight[i] = allocFastBuffer(imageSize);
		if(ball[0].ballDownRight[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (5 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballDownRight[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballDownRight[i] = ball[0].ballDownRight[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballUpRight[i] = allocFastBuffer(imageSize);
		if(ball[0].ballUpRight[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (6 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballUpRight[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballUpRight[i] = ball[0].ballUpRight[i];
	}
	for(int i = 0; i < NUMBER_OF_BALL_ANIMATIONS; i++) {
		ball[0].ballUp[i] = allocFastBuffer(imageSize);
		if(ball[0].ballUp[i] == NULL) { freeCompressedAsset(ballAnimsBuf, ballAnimsSize); closeBalls(); return FALSE; }
		convertCompactPlanarToInterleaved(fireballBase + (7 * NUMBER_OF_BALL_ANIMATIONS + i) * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].ballUp[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) ball[j].ballUp[i] = ball[0].ballUp[i];
	}

	/**
	 * Empty image (Fast RAM).
	 */
	UBYTE *empty = allocFastBuffer(imageSize);
	if(empty == NULL) {
		freeCompressedAsset(ballAnimsBuf, ballAnimsSize);
		closeBalls();
		return FALSE;
	}
	ball[0].empty = empty;

	int offset = 0;
	for(int i = 0;i < NUMBER_OF_HIT_ANIMATIONS;i++) {
		ball[0].hit[i] = getBobImageFlags(explosionImage, BALL_WIDTH, BALL_HEIGHT, 5, offset, MEMF_PUBLIC);
		for(int j=1;j<NUMBER_OF_BALLS;j++) {
			ball[j].hit[i] = ball[0].hit[i];
		}
		offset += BALL_WIDTH;
	}

	/**
	 * Rotating bomb animation frames (stored in Fast RAM to save ~7.7 KB Chip RAM).
	 */
	for(int i = 0; i < NUMBER_OF_BOMB_ANIMATIONS; i++) {
		ball[0].bomb[i] = allocFastBuffer(imageSize);
		if(ball[0].bomb[i] == NULL) {
			dprintf("%s: Unable to allocate memory for bomb frame %d\n", __FUNCTION__, i);
			freeCompressedAsset(ballAnimsBuf, ballAnimsSize);
			closeBalls();
			return FALSE;
		}
		convertCompactPlanarToInterleaved(bombBase + i * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].bomb[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) {
			ball[j].bomb[i] = ball[0].bomb[i];
		}
	}

	/**
	 * Rotating charged fire cyclone animation frames (stored in Fast RAM to save ~7.7 KB Chip RAM).
	 */
	for(int i = 0; i < NUMBER_OF_CYCLONE_ANIMATIONS; i++) {
		ball[0].cyclone[i] = allocFastBuffer(imageSize);
		if(ball[0].cyclone[i] == NULL) {
			dprintf("%s: Unable to allocate memory for cyclone frame %d\n", __FUNCTION__, i);
			freeCompressedAsset(ballAnimsBuf, ballAnimsSize);
			closeBalls();
			return FALSE;
		}
		convertCompactPlanarToInterleaved(cycloneBase + i * COMPACT_BALL_FRAME_WORDS, (UWORD *)ball[0].cyclone[i], 32, 5);
		for(int j = 1; j < NUMBER_OF_BALLS; j++) {
			ball[j].cyclone[i] = ball[0].cyclone[i];
		}
	}

	freeCompressedAsset(ballAnimsBuf, ballAnimsSize);

	/**
	 * Check if we got everything.
	 */
	for(int j=0;j< NUMBER_OF_BALL_ANIMATIONS;j++) {
		if(ball[0].ballUp[j] == NULL ||
		   ball[0].ballUpRight[j] == NULL ||
		   ball[0].ballRight[j] == NULL ||
		   ball[0].ballDownRight[j] == NULL ||
		   ball[0].ballDown[j] == NULL ||
		   ball[0].ballDownLeft[j] == NULL ||
		   ball[0].ballLeft[j] == NULL ||
		   ball[0].ballUpLeft[j] == NULL) {
			return FALSE;
		}
	}
	for(int j=0;j<NUMBER_OF_HIT_ANIMATIONS;j++) {
		if(ball[0].hit[j] == NULL) {
			return FALSE;
		}
	}
	for(int j=0;j<NUMBER_OF_BOMB_ANIMATIONS;j++) {
		if(ball[0].bomb[j] == NULL) {
			return FALSE;
		}
	}
	for(int j=0;j<NUMBER_OF_CYCLONE_ANIMATIONS;j++) {
		if(ball[0].cyclone[j] == NULL) {
			return FALSE;
		}
	}

	/* Allocate 1 small Chip RAM staging buffer (960 bytes) per active ball for hardware blits */
	for(int i = 0; i < NUMBER_OF_BALLS; i++) {
		ball[i].empty = empty;
		ball[i].chipImage = (UBYTE *)AllocMem(imageSize, MEMF_CHIP | MEMF_CLEAR);
		if (!ball[i].chipImage) {
			dprintf("%s: Unable to allocate chipImage staging buffer for ball %d\n", __FUNCTION__, i);
			closeBalls();
			return FALSE;
		}
		ball[i].currentSourceImage = NULL;
		ball[i].bob = createNativeBob(ball[i].chipImage, 0, 0, BALL_WIDTH, BALL_HEIGHT, rp->BitMap->Depth);
		if(!ball[i].bob) {
			closeBalls();
			return FALSE;
		}
		changeBallToImage(&ball[i], empty);
	}

	return TRUE;
}

void resetBallBobs() {
	for(int i = 0; i < NUMBER_OF_BALLS; i++) {
		if(ball[i].bob != NULL) {
			resetNativeBob(ball[i].bob);
		}
	}
}

void closeBalls() {
	dprintf("%s: Deleting Ball BOB's...\n", __FUNCTION__);
	ULONG sizeOfImage = getBobImageSize(BALL_WIDTH, BALL_HEIGHT, 5);

	for(int i=0; i < NUMBER_OF_BALLS; i++) {
		if(ball[i].bob != NULL) {
			deleteNativeBob(ball[i].bob);
			ball[i].bob = NULL;
		}
		if(ball[i].chipImage != NULL) {
			FreeMem(ball[i].chipImage, sizeOfImage);
			ball[i].chipImage = NULL;
		}
		ball[i].currentSourceImage = NULL;
	}

	dprintf("%s: Deleting bob image data with size %d\n", __FUNCTION__, sizeOfImage);
	for(int j=0; j < NUMBER_OF_BALL_ANIMATIONS; j++) {
		if(ball[0].ballUp[j] != NULL) {
			FreeMem(ball[0].ballUp[j], sizeOfImage);
			ball[0].ballUp[j] = NULL;
		}
		if(ball[0].ballUpRight[j] != NULL) {
			FreeMem(ball[0].ballUpRight[j], sizeOfImage);
			ball[0].ballUpRight[j] = NULL;
		}
		if(ball[0].ballRight[j] != NULL) {
			FreeMem(ball[0].ballRight[j], sizeOfImage);
			ball[0].ballRight[j] = NULL;
		}
		if(ball[0].ballDownRight[j] != NULL) {
			FreeMem(ball[0].ballDownRight[j], sizeOfImage);
			ball[0].ballDownRight[j] = NULL;
		}
		if(ball[0].ballDown[j] != NULL) {
			FreeMem(ball[0].ballDown[j], sizeOfImage);
			ball[0].ballDown[j] = NULL;
		}
		if(ball[0].ballDownLeft[j] != NULL) {
			FreeMem(ball[0].ballDownLeft[j], sizeOfImage);
			ball[0].ballDownLeft[j] = NULL;
		}
		if(ball[0].ballLeft[j] != NULL) {
			FreeMem(ball[0].ballLeft[j], sizeOfImage);
			ball[0].ballLeft[j] = NULL;
		}
		if(ball[0].ballUpLeft[j] != NULL) {
			FreeMem(ball[0].ballUpLeft[j], sizeOfImage);
			ball[0].ballUpLeft[j] = NULL;
		}
	}

	for(int j=0; j < NUMBER_OF_HIT_ANIMATIONS; j++) {
		if(ball[0].hit[j] != NULL) {
			FreeMem(ball[0].hit[j], sizeOfImage);
			ball[0].hit[j] = NULL;
		}
	}
	for(int j = 0; j < NUMBER_OF_BOMB_ANIMATIONS; j++) {
		if(ball[0].bomb[j] != NULL) {
			FreeMem(ball[0].bomb[j], sizeOfImage);
			ball[0].bomb[j] = NULL;
		}
	}
	for(int j = 0; j < NUMBER_OF_CYCLONE_ANIMATIONS; j++) {
		if(ball[0].cyclone[j] != NULL) {
			FreeMem(ball[0].cyclone[j], sizeOfImage);
			ball[0].cyclone[j] = NULL;
		}
	}
	if(ball[0].empty != NULL) {
		FreeMem(ball[0].empty, sizeOfImage);
		ball[0].empty = NULL;
	}

	for(int i = 1; i < NUMBER_OF_BALLS; i++) {
		ball[i].empty = NULL;
		for(int j = 0; j < NUMBER_OF_BALL_ANIMATIONS; j++) {
			ball[i].ballUp[j] = NULL;
			ball[i].ballUpRight[j] = NULL;
			ball[i].ballRight[j] = NULL;
			ball[i].ballDownRight[j] = NULL;
			ball[i].ballDown[j] = NULL;
			ball[i].ballDownLeft[j] = NULL;
			ball[i].ballLeft[j] = NULL;
			ball[i].ballUpLeft[j] = NULL;
		}
		for(int j = 0; j < NUMBER_OF_HIT_ANIMATIONS; j++) {
			ball[i].hit[j] = NULL;
		}
		for(int j = 0; j < NUMBER_OF_BOMB_ANIMATIONS; j++) {
			ball[i].bomb[j] = NULL;
		}
		for(int j = 0; j < NUMBER_OF_CYCLONE_ANIMATIONS; j++) {
			ball[i].cyclone[j] = NULL;
		}
	}

}

/**
 * Maps velocity vector (vx, vy) to the matching 8-way BallDirection enum.
 */
BallDirection getDirectionFromVelocity(short vx, short vy) {
	if (vx == 0 && vy < 0) return DIR_UP;
	if (vx > 0 && vy < 0) return DIR_UP_RIGHT;
	if (vx > 0 && vy == 0) return DIR_RIGHT;
	if (vx > 0 && vy > 0) return DIR_DOWN_RIGHT;
	if (vx == 0 && vy > 0) return DIR_DOWN;
	if (vx < 0 && vy > 0) return DIR_DOWN_LEFT;
	if (vx < 0 && vy == 0) return DIR_LEFT;
	if (vx < 0 && vy < 0) return DIR_UP_LEFT;
	return EMPTY;
}

/**
 * Scans the ball's current BOB mask to find the bounding box of solid pixels.
 * Returns TRUE if at least one solid pixel was found, with relative coordinates
 * [outLeft..outRight, outTop..outBottom] within 0..BALL_WIDTH-1 / 0..BALL_HEIGHT-1.
 */
BOOL getBallPixelBounds(const struct Ball *ball, WORD *outLeft, WORD *outRight, WORD *outTop, WORD *outBottom) {
	if (!ball || ball->hold != CASTLE_NONE || !ball->bob || !ball->bob->sourceMask) {
		return FALSE;
	}

	const UWORD *mask = (const UWORD *)ball->bob->sourceMask;
	WORD wordWidth = ball->bob->wordWidth;
	WORD minX = BALL_WIDTH;
	WORD maxX = -1;
	WORD minY = BALL_HEIGHT;
	WORD maxY = -1;

	for (WORD y = 0; y < BALL_HEIGHT; y++) {
		const UWORD *row = mask + (y * ball->bob->depth * wordWidth);
		for (WORD w = 0; w < 2; w++) { /* 32 pixels wide = 2 words */
			UWORD word = row[w];
			if (word != 0) {
				if (y < minY) minY = y;
				if (y > maxY) maxY = y;
				for (WORD b = 0; b < 16; b++) {
					if (word & (0x8000 >> b)) {
						WORD x = (w << 4) | b;
						if (x < minX) minX = x;
						if (x > maxX) maxX = x;
					}
				}
			}
		}
	}

	if (maxX < minX || maxY < minY) {
		return FALSE;
	}

	*outLeft = minX;
	*outRight = maxX;
	*outTop = minY;
	*outBottom = maxY;
	return TRUE;
}

/**
 * Tests pixel-perfect mask overlap between two balls.
 */
BOOL checkBallsPixelCollision(const struct Ball *b1, const struct Ball *b2) {
	if (!b1 || b1->hold != CASTLE_NONE || !b1->bob || !b1->bob->sourceMask ||
	    !b2 || b2->hold != CASTLE_NONE || !b2->bob || !b2->bob->sourceMask) {
		return FALSE;
	}

	WORD b1X = b1->posX;
	WORD b1Y = b1->posY;
	WORD b2X = b2->posX;
	WORD b2Y = b2->posY;

	WORD xStart = (b1X > b2X) ? b1X : b2X;
	WORD xEnd   = (b1X + BALL_WIDTH < b2X + BALL_WIDTH) ? (b1X + BALL_WIDTH) : (b2X + BALL_WIDTH);
	WORD yStart = (b1Y > b2Y) ? b1Y : b2Y;
	WORD yEnd   = (b1Y + BALL_HEIGHT < b2Y + BALL_HEIGHT) ? (b1Y + BALL_HEIGHT) : (b2Y + BALL_HEIGHT);

	if (xStart >= xEnd || yStart >= yEnd) {
		return FALSE;
	}

	const UWORD *b1MaskBase = (const UWORD *)b1->bob->sourceMask;
	const UWORD *b2MaskBase = (const UWORD *)b2->bob->sourceMask;
	WORD b1WordWidth = b1->bob->wordWidth;
	WORD b2WordWidth = b2->bob->wordWidth;

	for (WORD y = yStart; y < yEnd; y++) {
		WORD b1y = y - b1Y;
		WORD b2y = y - b2Y;
		const UWORD *b1Row = b1MaskBase + (b1y * b1->bob->depth * b1WordWidth);
		const UWORD *b2Row = b2MaskBase + (b2y * b2->bob->depth * b2WordWidth);

		for (WORD x = xStart; x < xEnd; x++) {
			WORD b1x = x - b1X;
			WORD b2x = x - b2X;
			if ((b1Row[b1x >> 4] & (0x8000 >> (b1x & 15))) &&
			    (b2Row[b2x >> 4] & (0x8000 >> (b2x & 15)))) {
				return TRUE;
			}
		}
	}
	return FALSE;
}

/**
 * Checks and handles collision between active fireballs.
 * Supports both standard bounding box and optional pixel-perfect detection.
 * On collision, fireballs bounce away from each other elastically.
 */
void checkBallToBallCollision(void) {
	if (ballinplay < 1) {
		return;
	}

	for (short i = 0; i < NUMBER_OF_BALLS - 1; i++) {
		for (short j = i + 1; j < NUMBER_OF_BALLS; j++) {
			struct Ball *b1 = &ball[i];
			struct Ball *b2 = &ball[j];

			if (b1->hold != CASTLE_NONE || b2->hold != CASTLE_NONE ||
			    b1->stoneexplosion > 0 || b2->stoneexplosion > 0 ||
			    b1->collisionDelay > 0 || b2->collisionDelay > 0) {
				continue;
			}

			/* Broadphase bounding box check (32x32) */
			if (b1->posX + BALL_WIDTH <= b2->posX ||
			    b1->posX >= b2->posX + BALL_WIDTH ||
			    b1->posY + BALL_HEIGHT <= b2->posY ||
			    b1->posY >= b2->posY + BALL_HEIGHT) {
				continue;
			}

			BOOL collided = FALSE;
			if (pixelPerfectCollision) {
				collided = checkBallsPixelCollision(b1, b2);
			} else {
				/* Standard bounding-box collision: 12x12 core inside 32x32 BOB */
				short b1Left   = b1->posX + 10;
				short b1Right  = b1->posX + 22;
				short b1Top    = b1->posY + 10;
				short b1Bottom = b1->posY + 22;

				short b2Left   = b2->posX + 10;
				short b2Right  = b2->posX + 22;
				short b2Top    = b2->posY + 10;
				short b2Bottom = b2->posY + 22;

				if (b1Left < b2Right && b1Right > b2Left &&
				    b1Top < b2Bottom && b1Bottom > b2Top) {
					collided = TRUE;
				}
			}

			if (collided) {
				WORD dx = b2->posX - b1->posX;
				WORD dy = b2->posY - b1->posY;

				if (dx == 0 && dy == 0) {
					dx = (b1->velocityX != 0) ? b1->velocityX : 1;
					dy = (b1->velocityY != 0) ? b1->velocityY : 1;
				}

				WORD absDx = (dx < 0) ? -dx : dx;
				WORD absDy = (dy < 0) ? -dy : dy;

				short vx1 = b1->velocityX;
				short vy1 = b1->velocityY;
				short vx2 = b2->velocityX;
				short vy2 = b2->velocityY;

				if (absDx > absDy * 2) {
					/* Primarily horizontal collision */
					vx1 = (dx > 0) ? -BALLSPEED : BALLSPEED;
					vx2 = (dx > 0) ? BALLSPEED : -BALLSPEED;
					if (vy1 == 0 && vy2 == 0) {
						vy1 = (dy > 0) ? -BALLSPEED : BALLSPEED;
						vy2 = (dy > 0) ? BALLSPEED : -BALLSPEED;
					}
				} else if (absDy > absDx * 2) {
					/* Primarily vertical collision */
					vy1 = (dy > 0) ? -BALLSPEED : BALLSPEED;
					vy2 = (dy > 0) ? BALLSPEED : -BALLSPEED;
					if (vx1 == 0 && vx2 == 0) {
						vx1 = (dx > 0) ? -BALLSPEED : BALLSPEED;
						vx2 = (dx > 0) ? BALLSPEED : -BALLSPEED;
					}
				} else {
					/* Diagonal collision */
					vx1 = (dx > 0) ? -BALLSPEED : BALLSPEED;
					vx2 = (dx > 0) ? BALLSPEED : -BALLSPEED;
					vy1 = (dy > 0) ? -BALLSPEED : BALLSPEED;
					vy2 = (dy > 0) ? BALLSPEED : -BALLSPEED;
				}

				changeBallTo(b1, getDirectionFromVelocity(vx1, vy1));
				changeBallTo(b2, getDirectionFromVelocity(vx2, vy2));

				setBallPosition(b1);
				setBallPosition(b2);

				b1->collisionDelay = 6;
				b2->collisionDelay = 6;

				playBoing();
			}
		}
	}
}

/**
 * Checks collision with screen arena boundaries.
 * Keeps the fireball head cleanly within the arena interior and reflects smoothly without visual jumps.
 */
void checkArenaBoundaryCollision(struct Ball *ball) {
	if (!ball || ball->hold != CASTLE_NONE) return;

	/* Quick broadphase check: skip if far from all edges */
	if (ball->posX > 16 && ball->posX < resolutionX - 48 &&
	    ball->posY > 16 && ball->posY < resolutionY - 48) {
		return;
	}

	WORD minX, maxX, minY, maxY;
	if (!getBallPixelBounds(ball, &minX, &maxX, &minY, &maxY)) {
		if (ball->release == 1 || ball->bombflag != 0) {
			minX = 9;
			maxX = 22;
			minY = 9;
			maxY = 22;
		} else {
			BallDirection d = getDirectionFromVelocity(ball->velocityX, ball->velocityY);
			if (d >= 0 && d < 8) {
				minX = fireballHeadCenter[d].x - 4;
				maxX = fireballHeadCenter[d].x + 4;
				minY = fireballHeadCenter[d].y - 4;
				maxY = fireballHeadCenter[d].y + 4;
			} else {
				return;
			}
		}
	}

	WORD actualLeft   = ball->posX + minX;
	WORD actualRight  = ball->posX + maxX;
	WORD actualTop    = ball->posY + minY;
	WORD actualBottom = ball->posY + maxY;

	BOOL reflected = FALSE;

	/* Right arena wall (actualRight >= resolutionX - 1) */
	if (actualRight >= resolutionX - 1 && ball->velocityX > 0) {
		WORD pen = actualRight - (resolutionX - 1);
		reflectLeftwards(ball, 0);
		if (pen > 0) ball->posX -= pen;
		reflected = TRUE;
	} else if (actualLeft <= 0 && ball->velocityX < 0) {
		/* Left arena wall (actualLeft <= 0) */
		WORD pen = -actualLeft;
		reflectRightwards(ball, 0);
		if (pen > 0) ball->posX += pen;
		reflected = TRUE;
	}

	/* Bottom arena wall (actualBottom >= resolutionY - 1) */
	if (actualBottom >= resolutionY - 1 && ball->velocityY > 0) {
		WORD pen = actualBottom - (resolutionY - 1);
		reflectUpwards(ball, 0);
		if (pen > 0) ball->posY -= pen;
		reflected = TRUE;
	} else if (actualTop <= 0 && ball->velocityY < 0) {
		/* Top arena wall (actualTop <= 0) */
		WORD pen = -actualTop;
		reflectDownwards(ball, 0);
		if (pen > 0) ball->posY += pen;
		reflected = TRUE;
	}

	/* Safety clamp: directional fireball head offset within screen bounds */
	if (ball->release == 0 && ball->bombflag == 0) {
		BallDirection curDir = getDirectionFromVelocity(ball->velocityX, ball->velocityY);
		if (curDir >= 0 && curDir < 8) {
			WORD headX = ball->posX + fireballHeadCenter[curDir].x;
			WORD headY = ball->posY + fireballHeadCenter[curDir].y;
			if (headX < 4) {
				ball->posX += (4 - headX);
				if (ball->velocityX < 0) {
					reflectRightwards(ball, 0);
					reflected = TRUE;
				}
			} else if (headX > resolutionX - 5) {
				ball->posX -= (headX - (resolutionX - 5));
				if (ball->velocityX > 0) {
					reflectLeftwards(ball, 0);
					reflected = TRUE;
				}
			}
			if (headY < 4) {
				ball->posY += (4 - headY);
				if (ball->velocityY < 0) {
					reflectDownwards(ball, 0);
					reflected = TRUE;
				}
			} else if (headY > resolutionY - 5) {
				ball->posY -= (headY - (resolutionY - 5));
				if (ball->velocityY > 0) {
					reflectUpwards(ball, 0);
					reflected = TRUE;
				}
			}
		}
	}

	/* Final safety boundaries: keep BOB intersecting the visible screen */
	if (ball->posX < -(BALL_WIDTH - 4)) {
		ball->posX = -(BALL_WIDTH - 4);
		if (ball->velocityX < 0) {
			reflectRightwards(ball, 0);
			reflected = TRUE;
		}
	} else if (ball->posX > resolutionX - 4) {
		ball->posX = resolutionX - 4;
		if (ball->velocityX > 0) {
			reflectLeftwards(ball, 0);
			reflected = TRUE;
		}
	}
	if (ball->posY < -(BALL_HEIGHT - 4)) {
		ball->posY = -(BALL_HEIGHT - 4);
		if (ball->velocityY < 0) {
			reflectDownwards(ball, 0);
			reflected = TRUE;
		}
	} else if (ball->posY > resolutionY - 4) {
		ball->posY = resolutionY - 4;
		if (ball->velocityY > 0) {
			reflectUpwards(ball, 0);
			reflected = TRUE;
		}
	}

	if (reflected) {
		playRicochet();
	}
}

