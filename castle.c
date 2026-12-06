#include "castle.h"
#include "system.h"
#include "joystick.h"
#include "paddle.h"
#include "ai.h"
#include "sfx.h"
#include "animation.h"
#include "game.h"
#include "bob.h"
#include "keyboard_input.h"
#include "helmet_images.h"
#include "paddle_images.h"
#include "sprite.h"

struct Castle castles[4];
BOOL pixelPerfectCollision = FALSE;

void movePaddle(struct Castle *castle) {
	if (!castle->isDestroyed) {
		WORD mouseDx = 0;
		switch(castle->inputType) {
		case Joystick1: {
			BYTE mouseState = 0;
			/* Allow Port 1 mouse for Player 1 whenever Port 1 is not used by Joystick2 */
			if (castles[CASTLE_LOWER_RIGHT].inputType != Joystick2) {
				mouseState = readMousePlayer1(&mouseDx);
			}
			castle->joyState = readjoystick1() | readKeyboardPlayer1() | mouseState;
			if (mouseDx != 0) {
				castle->axises.pos += mouseDx;
				if (castle->axises.pos < 0) {
					castle->axises.pos = 0;
				} else if (castle->axises.pos > castle->axises.length) {
					castle->axises.pos = castle->axises.length;
				}
			}
			break;
		}
		case Joystick2:
			castle->joyState = readjoystick2();
			break;
		case Computer1:
			castle->joyState = computerMoveLowerLeft();
			break;
		case Computer2:
			castle->joyState = computerMoveLowerRight();
			break;
		case Computer3:
			castle->joyState = computerMoveUpperLeft();
			break;
		case Computer4:
			castle->joyState = computerMoveUpperRight();
			break;
		case Paddle1:
			readPaddle(Paddle1);
			break;
		case Paddle2:
			readPaddle(Paddle2);
			break;
		case Paddle3:
			readPaddle(Paddle3);
			break;
		case Paddle4:
			readPaddle(Paddle4);
			break;
		}
		calculatePaddlePosition(castle);
		/* Propagate mouse horizontal direction into joyState after calculatePaddlePosition()
		 * so Holdball() can aim diagonal throws without double-stepping the paddle. */
		if (mouseDx > 0) {
			castle->joyState |= (1UL << RIGHT);
		} else if (mouseDx < 0) {
			castle->joyState |= (1UL << LEFT);
		}
		if (castle->bob) {
			castle->bob->x = castle->posX;
			castle->bob->y = castle->posY;
		}
	}
}

void calculatePaddlePosition(struct Castle *castle) {
	if(castle->inputType == Paddle1 || castle->inputType == Paddle2 ||castle->inputType == Paddle3 ||castle->inputType == Paddle4) {
		/**
		 * readPaddle directly sets axises.pos, so nothing to be done here.
		 */
	} else {
		/* Paddle movement step per frame:
		 * - Human joysticks: 4 px/frame
		 * - Demo mode: 4 px/frame (swift, dynamic rallies)
		 * - Computer opponent:
		 *     Round 0 (Stage 1): 2 px/frame (approachable opening stage)
		 *     Round 1 (Stage 2): 2.5 px/frame alternating 2/3 (gentle step up)
		 *     Round 2 (Stage 3): 3 px/frame (responsive defense; gives human at 4 px a fair mobility edge)
		 *     Round 3+ (Stage 4+): 4 px/frame (full human joystick speed)
		 */
		short step;
		if (demoModeActive || castle->inputType == Joystick1 || castle->inputType == Joystick2) {
			step = 4;
		} else if (roundNo == 0) {
			step = 2;
		} else if (roundNo == 1) {
			step = (short)(2 + (toggleFrame & 1));
		} else if (roundNo == 2) {
			step = 3;
		} else {
			step = 4;
		}
		if (rightPressed(castle->joyState)) {
			castle->axises.pos += step;
			if (castle->axises.pos > castle->axises.length) {
				castle->axises.pos = castle->axises.length;
			}
		} else if (leftPressed(castle->joyState)) {
			castle->axises.pos -= step;
			if (castle->axises.pos < 0) {
				castle->axises.pos = 0;
			}
		}
	}

	short c = castle - castles;
	PaddleAxis newAxis;

	switch (c) {
	case CASTLE_LOWER_LEFT:
		if (castle->axises.pos <= castle->axises.edge) {
			newAxis = Horizontal;
			castle->posX = castle->axises.xOffset + castle->axises.pos;
			castle->posY = castle->axises.yAxis;
		} else {
			newAxis = Vertical;
			castle->posX = castle->axises.xAxis;
			castle->posY = castle->axises.yAxis + (castle->axises.pos - castle->axises.edge);
		}
		break;
	case CASTLE_UPPER_LEFT:
		if (castle->axises.pos <= castle->axises.edge) {
			newAxis = Horizontal;
			castle->posX = castle->axises.xOffset + castle->axises.pos;
			castle->posY = castle->axises.yAxis;
		} else {
			newAxis = Vertical;
			castle->posX = castle->axises.xAxis;
			castle->posY = castle->axises.yAxis - (castle->axises.pos - castle->axises.edge);
		}
		break;
	case CASTLE_LOWER_RIGHT:
		if (castle->axises.pos > castle->axises.edge) {
			newAxis = Horizontal;
			castle->posX = castle->axises.xOffset + castle->axises.pos;
			castle->posY = castle->axises.yAxis;
		} else {
			newAxis = Vertical;
			castle->posX = castle->axises.xAxis;
			castle->posY = castle->axises.yAxis + (castle->axises.edge - castle->axises.pos);
		}
		break;
	case CASTLE_UPPER_RIGHT:
		if (castle->axises.pos > castle->axises.edge) {
			newAxis = Horizontal;
			castle->posX = castle->axises.xOffset + castle->axises.pos;
			castle->posY = castle->axises.yAxis;
		} else {
			newAxis = Vertical;
			castle->posX = castle->axises.xAxis;
			castle->posY = castle->axises.yAxis - (castle->axises.edge - castle->axises.pos);
		}
		break;
	default:
		newAxis = Horizontal;
		break;
	}

	if (newAxis != castle->actualAxis) {
		castle->actualAxis = newAxis;
		if (!castle->skullIsShown && castle->bob) {
			if (castle->actualAxis == Horizontal) {
				changeImage(castle->bob, castle->paddleHorizontal);
			} else {
				changeImage(castle->bob, castle->paddleVertical);
			}
		}
	}
}

/**
 * Checks whether the ball is moving from inside the castle towards the arena.
 * Shields only deflect incoming attacks from the arena; balls exiting the castle
 * from the inside pass freely through the shield.
 */
BOOL isBallFromInsideCastle(const struct Ball *ball, short castleIdx) {
	if (castleIdx == CASTLE_UPPER_LEFT) {
		if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
			/* Castle is above (Y < paddle); ball moving downwards is exiting into the arena */
			return (ball->velocityY > 0);
		} else {
			/* Castle is to the left (X < paddle); ball moving rightwards is exiting into the arena */
			return (ball->velocityX > 0);
		}
	} else if (castleIdx == CASTLE_UPPER_RIGHT) {
		if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
			/* Castle is above (Y < paddle); ball moving downwards is exiting into the arena */
			return (ball->velocityY > 0);
		} else {
			/* Castle is to the right (X > paddle); ball moving leftwards is exiting into the arena */
			return (ball->velocityX < 0);
		}
	} else if (castleIdx == CASTLE_LOWER_LEFT) {
		if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
			/* Castle is below (Y > paddle); ball moving upwards is exiting into the arena */
			return (ball->velocityY < 0);
		} else {
			/* Castle is to the left (X < paddle); ball moving rightwards is exiting into the arena */
			return (ball->velocityX > 0);
		}
	} else if (castleIdx == CASTLE_LOWER_RIGHT) {
		if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
			/* Castle is below (Y > paddle); ball moving upwards is exiting into the arena */
			return (ball->velocityY < 0);
		} else {
			/* Castle is to the right (X > paddle); ball moving leftwards is exiting into the arena */
			return (ball->velocityX < 0);
		}
	}
	return FALSE;
}

/**
 * Pixel-perfect collision test between the ball BOB and a castle's shield BOB.
 * Tests 1-bit transparency masks of both BOBs across their bounding intersection.
 */
BOOL checkPaddlePixelCollision(const struct Ball *ball, short castleIdx) {
	if (!ball || ball->hold != CASTLE_NONE || !ball->bob || !ball->bob->sourceMask ||
	    castleIdx < 0 || castleIdx > 3 ||
	    !castles[castleIdx].bob || !castles[castleIdx].bob->sourceMask) {
		return FALSE;
	}

	WORD bX = ball->posX;
	WORD bY = ball->posY;
	WORD pX = castles[castleIdx].posX;
	WORD pY = castles[castleIdx].posY;

	WORD xStart = (bX > pX) ? bX : pX;
	WORD xEnd   = (bX + BALL_WIDTH < pX + PADDLE_WIDTH) ? (bX + BALL_WIDTH) : (pX + PADDLE_WIDTH);
	WORD yStart = (bY > pY) ? bY : pY;
	WORD yEnd   = (bY + BALL_HEIGHT < pY + PADDLE_HEIGHT) ? (bY + BALL_HEIGHT) : (pY + PADDLE_HEIGHT);

	if (xStart >= xEnd || yStart >= yEnd) {
		return FALSE;
	}

	const UWORD *bMaskBase = (const UWORD *)ball->bob->sourceMask;
	const UWORD *pMaskBase = (const UWORD *)castles[castleIdx].bob->sourceMask;
	WORD bWordWidth = ball->bob->wordWidth;
	WORD pWordWidth = castles[castleIdx].bob->wordWidth;

	for (WORD y = yStart; y < yEnd; y++) {
		WORD by = y - bY;
		WORD py = y - pY;
		const UWORD *bRow = bMaskBase + (by * ball->bob->depth * bWordWidth);
		const UWORD *pRow = pMaskBase + (py * castles[castleIdx].bob->depth * pWordWidth);

		for (WORD x = xStart; x < xEnd; x++) {
			WORD bx = x - bX;
			WORD px = x - pX;
			if ((bRow[bx >> 4] & (0x8000 >> (bx & 15))) &&
			    (pRow[px >> 4] & (0x8000 >> (px & 15)))) {
				return TRUE;
			}
		}
	}
	return FALSE;
}

/**
 * Checks collision between the ball and all active castle paddles.
 * Supports both standard bounding-box and optional pixel-perfect collision.
 * Returns the castle index (0..3) if colliding, or -1 (CASTLE_NONE) if no collision.
 * Balls moving from inside the castle pass freely through the shield.
 */
short checkPaddleCollision(struct Ball *ball) {
	if (!ball || ball->hold != CASTLE_NONE) {
		return -1;
	}

	for(short i = 0; i < 4; i++) {
		if(castles[i].isDestroyed) continue;

		/* The ball should not collide with or reflect from the shield if
		 * it is moving from inside the castle out into the arena */
		if(isBallFromInsideCastle(ball, i)) continue;

		if (pixelPerfectCollision) {
			/* Pixel-perfect collision: broadphase BOB overlap check followed by mask test */
			if (ball->posX < castles[i].posX + PADDLE_WIDTH &&
			    ball->posX + BALL_WIDTH > castles[i].posX &&
			    ball->posY < castles[i].posY + PADDLE_HEIGHT &&
			    ball->posY + BALL_HEIGHT > castles[i].posY) {
				if (checkPaddlePixelCollision(ball, i)) {
					return i;
				}
			}
		} else {
			/* Standard bounding-box collision: 12x12 core in 32x32 BOB vs 11x11 heater shield */
			short bLeft   = ball->posX + 10;
			short bRight  = ball->posX + 22;
			short bTop    = ball->posY + 10;
			short bBottom = ball->posY + 22;

			short pLeft   = castles[i].posX + 2;
			short pRight  = castles[i].posX + 13;
			short pTop    = castles[i].posY + 4;
			short pBottom = castles[i].posY + 15;

			/* AABB overlap test */
			if(bLeft < pRight && bRight > pLeft && bTop < pBottom && bBottom > pTop) {
				return i;
			}
		}
	}
	return -1;
}

void paddleReflect(struct Ball *ball, short castleNr) {
	if (!ball || isBallFromInsideCastle(ball, castleNr)) return;
	playBoing();
	ball->release = 0;

	short outVx = ball->velocityX;
	short outVy = ball->velocityY;

	if (castles[castleNr].actualAxis == Horizontal) {
		/* Horizontal shield: primary reflection is vertical into the arena */
		outVy = (castleNr == CASTLE_LOWER_LEFT || castleNr == CASTLE_LOWER_RIGHT) ? -BALLSPEED : BALLSPEED;

		WORD paddleMidX = castles[castleNr].posX + 8;
		WORD ballMidX   = ball->posX + 16;
		WORD offsetX    = ballMidX - paddleMidX;

		if (rightPressed(castles[castleNr].joyState) || offsetX > 2) {
			outVx = BALLSPEED;
		} else if (leftPressed(castles[castleNr].joyState) || offsetX < -2) {
			outVx = -BALLSPEED;
		} else {
			/* Center hit: angle towards the open arena center to avoid closed edge traps */
			outVx = (castleNr == CASTLE_LOWER_LEFT || castleNr == CASTLE_UPPER_LEFT) ? BALLSPEED : -BALLSPEED;
		}
	} else {
		/* Vertical shield: primary reflection is horizontal into the arena */
		outVx = (castleNr == CASTLE_LOWER_LEFT || castleNr == CASTLE_UPPER_LEFT) ? BALLSPEED : -BALLSPEED;

		WORD paddleMidY = castles[castleNr].posY + 8;
		WORD ballMidY   = ball->posY + 16;
		WORD offsetY    = ballMidY - paddleMidY;

		if (offsetY > 2) {
			outVy = BALLSPEED;
		} else if (offsetY < -2) {
			outVy = -BALLSPEED;
		} else {
			/* Center hit: angle towards the open arena center to avoid closed edge traps */
			outVy = (castleNr == CASTLE_UPPER_LEFT || castleNr == CASTLE_UPPER_RIGHT) ? BALLSPEED : -BALLSPEED;
		}
	}

	changeBallTo(ball, getDirectionFromVelocity(outVx, outVy));
	ball->collisionDelay = 12;
}

Tile *findTargetDamageTile(struct Ball *ball, short castleNum, int *outDir) {
	if (castleNum < 0 || castleNum > 3) return NULL;

	short saveBallX = ball->posX;
	short saveBallY = ball->posY;
	Tile *tile = NULL;
	int dir = ARROW_DIR_DOWN;

	/* If paddle is on the outer edge of the castle (towards the arena center),
	 * aim diagonally inward toward the castle instead of straight cardinal */
	BOOL atEdge = (abs(castles[castleNum].axises.pos - castles[castleNum].axises.edge) <= 26);

	if (atEdge) {
		short stepX = 0;
		short stepY = 0;
		int diagDir = 0;

		switch (castleNum) {
		case CASTLE_LOWER_LEFT:
			diagDir = ARROW_DIR_DOWN_LEFT;
			stepX = -8;
			stepY = 8;
			break;
		case CASTLE_UPPER_LEFT:
			diagDir = ARROW_DIR_UP_LEFT;
			stepX = -8;
			stepY = -8;
			break;
		case CASTLE_LOWER_RIGHT:
			diagDir = ARROW_DIR_DOWN_RIGHT;
			stepX = 8;
			stepY = 8;
			break;
		case CASTLE_UPPER_RIGHT:
			diagDir = ARROW_DIR_UP_RIGHT;
			stepX = 8;
			stepY = -8;
			break;
		}

		while (tile == NULL &&
		       ball->posX > 0 && ball->posX < resolutionX &&
		       ball->posY > 0 && ball->posY < resolutionY) {
			ball->posX += stepX;
			ball->posY += stepY;
			tile = checkForBackgroundCollision(ball);
		}

		if (tile != NULL) {
			ball->posX = saveBallX;
			ball->posY = saveBallY;
			if (outDir) *outDir = diagDir;
			return tile;
		}

		/* If diagonal ray did not hit a surviving brick, reset coordinates and fall back to cardinal */
		ball->posX = saveBallX;
		ball->posY = saveBallY;
	}

	/* Standard cardinal search */
	if (castleNum == CASTLE_LOWER_LEFT) {
		if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
			dir = ARROW_DIR_DOWN;
			while(tile == NULL && ball->posY < resolutionY && ball->posY > 0) {
				ball->posY += 10;
				tile = checkForBackgroundCollision(ball);
			}
		} else {
			dir = ARROW_DIR_LEFT;
			while(tile == NULL && ball->posX > 0 && ball->posX < resolutionX) {
				ball->posX -= 10;
				tile = checkForBackgroundCollision(ball);
			}
		}
	} else if (castleNum == CASTLE_LOWER_RIGHT) {
		if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
			dir = ARROW_DIR_DOWN;
			while(tile == NULL && ball->posY < resolutionY && ball->posY > 0) {
				ball->posY += 10;
				tile = checkForBackgroundCollision(ball);
			}
		} else {
			dir = ARROW_DIR_RIGHT;
			while(tile == NULL && ball->posX > 0 && ball->posX < resolutionX) {
				ball->posX += 10;
				tile = checkForBackgroundCollision(ball);
			}
		}
	} else if (castleNum == CASTLE_UPPER_LEFT) {
		if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
			dir = ARROW_DIR_UP;
			while(tile == NULL && ball->posY < resolutionY && ball->posY > 0) {
				ball->posY -= 10;
				tile = checkForBackgroundCollision(ball);
			}
		} else {
			dir = ARROW_DIR_LEFT;
			while(tile == NULL && ball->posX > 0 && ball->posX < resolutionX) {
				ball->posX -= 10;
				tile = checkForBackgroundCollision(ball);
			}
		}
	} else if (castleNum == CASTLE_UPPER_RIGHT) {
		if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
			dir = ARROW_DIR_UP;
			while(tile == NULL && ball->posY < resolutionY && ball->posY > 0) {
				ball->posY -= 10;
				tile = checkForBackgroundCollision(ball);
			}
		} else {
			dir = ARROW_DIR_RIGHT;
			while(tile == NULL && ball->posX > 0 && ball->posX < resolutionX) {
				ball->posX += 10;
				tile = checkForBackgroundCollision(ball);
			}
		}
	}

	ball->posX = saveBallX;
	ball->posY = saveBallY;

	if (tile != NULL) {
		int tCol = tile->x / 16;
		int tRow = tile->y / 16;

		/* Outside-to-inward destruction rule: ensure outer battlements/merlons and outer walls
		 * absorb damage before inner layers directly behind them can be damaged */
		if (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) {
			/* If target is in row 12+ behind an intact merlon in row 11, damage the outer merlon first */
			if (tRow >= 12 && playFieldTiles[11][tCol].description.tileNumber == 21 && playFieldTiles[11][tCol].health > 0) {
				tile = &playFieldTiles[11][tCol];
			} else if (tRow > 12 && playFieldTiles[12][tCol].health > 0) {
				/* If target is inner wall (row 13+), damage the outer wall (row 12) first */
				tile = &playFieldTiles[12][tCol];
			}
		} else if (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) {
			/* If target is in row 3- behind an intact merlon in row 4, damage the outer merlon first */
			if (tRow <= 3 && playFieldTiles[4][tCol].description.tileNumber == 22 && playFieldTiles[4][tCol].health > 0) {
				tile = &playFieldTiles[4][tCol];
			} else if (tRow < 3 && playFieldTiles[3][tCol].health > 0) {
				/* If target is inner wall (row 2-), damage the outer wall (row 3) first */
				tile = &playFieldTiles[3][tCol];
			}
		}

		if (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_LOWER_LEFT) {
			/* Left castles vertical wall: outer pinnacle is at col 6 */
			if (tCol <= 5 && playFieldTiles[tRow][6].description.tileNumber == 24 && playFieldTiles[tRow][6].health > 0) {
				tile = &playFieldTiles[tRow][6];
			} else if (tCol < 5 && playFieldTiles[tRow][5].health > 0) {
				tile = &playFieldTiles[tRow][5];
			}
		} else if (castleNum == CASTLE_UPPER_RIGHT || castleNum == CASTLE_LOWER_RIGHT) {
			/* Right castles vertical wall: outer pinnacle is at col 13 */
			if (tCol >= 14 && playFieldTiles[tRow][13].description.tileNumber == 23 && playFieldTiles[tRow][13].health > 0) {
				tile = &playFieldTiles[tRow][13];
			} else if (tCol > 14 && playFieldTiles[tRow][14].health > 0) {
				tile = &playFieldTiles[tRow][14];
			}
		}
	}

	if (outDir) *outDir = dir;
	return tile;
}

void eatCastle(struct Ball *ball) {
	short castleNum = ball->hold;
	if (castleNum < 0 || castleNum > 3) return;

	/* 30 seconds at 50 FPS (PAL) = 1500 frames to deplete 20 health */
	/* 1500 / 20 = 75 frames per 1 health point */
	castles[castleNum].eatSubTimer++;
	if (castles[castleNum].eatSubTimer >= 75) {
		castles[castleNum].eatSubTimer = 0;

		int arrowDir = 0;
		Tile *target = findTargetDamageTile(ball, castleNum, &arrowDir);
		if (target != NULL) {
			/* Map arrow direction (0..7) to DAMAGE_DIR */
			UBYTE dDir = DAMAGE_DIR_TOP;
			if (arrowDir == ARROW_DIR_DOWN || arrowDir == ARROW_DIR_DOWN_LEFT || arrowDir == ARROW_DIR_DOWN_RIGHT) {
				dDir = DAMAGE_DIR_TOP;         /* Moving DOWN -> hits TOP of tile */
			} else if (arrowDir == ARROW_DIR_UP || arrowDir == ARROW_DIR_UP_LEFT || arrowDir == ARROW_DIR_UP_RIGHT) {
				dDir = DAMAGE_DIR_BOTTOM;      /* Moving UP -> hits BOTTOM of tile */
			} else if (arrowDir == ARROW_DIR_RIGHT) {
				dDir = DAMAGE_DIR_LEFT;        /* Moving RIGHT -> hits LEFT of tile */
			} else if (arrowDir == ARROW_DIR_LEFT) {
				dDir = DAMAGE_DIR_RIGHT;       /* Moving LEFT -> hits RIGHT of tile */
			}
			damageTile(target, 1, dDir);
		}
	}
}

Tile *checkDamageVertical(struct Ball *ball, int increment) {
	short saveBallY = ball->posY;
	Tile* tile = NULL;
	while(tile == NULL && ball->posY < resolutionY && ball->posY > 0) {
		ball->posY += increment;
		tile = checkForBackgroundCollision(ball);
	}
	ball->posY = saveBallY;
	if(tile != NULL) {
		/* Damage from holding ball: increment > 0 means ball is above tile (damage from top), increment < 0 means below tile (damage from bottom) */
		UBYTE dir = (increment > 0) ? DAMAGE_DIR_TOP : DAMAGE_DIR_BOTTOM;
		damageTile(tile, 1, dir);
	}
	return tile;
}

Tile *checkDamageHorizontal(struct Ball *ball, int increment) {
	short saveBallX = ball->posX;
	Tile* tile = NULL;
	while(tile == NULL && ball->posX > 0 && ball->posX < resolutionX) {
		ball->posX += increment;
		tile = checkForBackgroundCollision(ball);
	}
	ball->posX = saveBallX;
	if(tile != NULL) {
		/* Damage from holding ball: increment > 0 means ball is to the left (damage from left), increment < 0 means to the right (damage from right) */
		UBYTE dir = (increment > 0) ? DAMAGE_DIR_LEFT : DAMAGE_DIR_RIGHT;
		damageTile(tile, 1, dir);
	}
	return tile;
}

/**
 * Shows animated castle explosion.
 */
void drawCastleExplosion(long explx, long exply, struct RastPort *rp) {
	playExplosion();
	startExplosion(explx, exply, rp);
}

/**
 * Demolishes a specific section of a castle quadrant according to the 3-phase
 * cascading explosion timeline:
 *   Stage 0 (T=0, Inner Sanctum): King's throne blast, clears collisions, restores
 *           landscape under 48x32 sanctum and renders organic charred blast crater.
 *   Stage 1 (T=1, Wall Breach): Main horizontal wall and merlon collapse (rows 2..4).
 *   Stage 2 (T=2, Curtain Wall): Vertical wall and tower base collapse (rows 0..1, cols 3..6).
 */
void demolishCastleStage(short castleNum, short stage) {
	if (castleNum < 0 || castleNum > 3 || stage < 0 || stage > 2) return;

	WORD startCol, endCol, startRow, endRow;
	WORD maxCols = resolutionX / 16;
	WORD maxRows = resolutionY / 16;

	switch (castleNum) {
	case CASTLE_UPPER_LEFT:
		startCol = 0;  endCol = 6;
		startRow = 0;  endRow = 4;
		break;
	case CASTLE_UPPER_RIGHT:
		startCol = 13; endCol = maxCols - 1;
		startRow = 0;  endRow = 4;
		break;
	case CASTLE_LOWER_LEFT:
		startCol = 0;  endCol = 6;
		startRow = maxRows - 5; endRow = maxRows - 1;
		break;
	case CASTLE_LOWER_RIGHT:
		startCol = 13; endCol = maxCols - 1;
		startRow = maxRows - 5; endRow = maxRows - 1;
		break;
	default:
		return;
	}

	int rubbleBase = getRubbleBaseTile();

	if (stage == 0) {
		/* STAGE 0: Inner Sanctum Blast (T=0)
		 * 1. Clear collisions for the entire castle quadrant so active balls pass freely
		 *    and don't trigger ghost bounces or unwanted tile damage during demolition. */
		for (WORD r = startRow; r <= endRow; r++) {
			for (WORD c = startCol; c <= endCol; c++) {
				Tile *t = &playFieldTiles[r][c];
				t->description.collisionArea.minX = 0;
				t->description.collisionArea.maxX = 0;
				t->description.collisionArea.minY = 0;
				t->description.collisionArea.maxY = 0;
				t->health = 0;
			}
		}

		/* 2. Fast landscape restore over the 48x32 inner sanctum area */
		WORD sanctumX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 0 : (resolutionX - 48);
		WORD sanctumY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 0 : (resolutionY - 32);

		copyLandscapeRect(sanctumX, sanctumY, 48, 32, hiddenRastPorts[0]);
		copyLandscapeRect(sanctumX, sanctumY, 48, 32, hiddenRastPorts[1]);

		/* 3. Render organic charred sanctum with glowing embers on both double buffers */
		drawBurnedSanctum(castleNum, hiddenRastPorts[0]);
		drawBurnedSanctum(castleNum, hiddenRastPorts[1]);

		/* 4. Update sanctum tiles in playFieldTiles (rRel <= 1 && cRel <= 2) to 0 */
		for (WORD rRel = 0; rRel <= 1; rRel++) {
			for (WORD cRel = 0; cRel <= 2; cRel++) {
				WORD r, c;
				if (castleNum == CASTLE_LOWER_LEFT) {
					r = (maxRows - 1) - rRel;
					c = cRel;
				} else if (castleNum == CASTLE_LOWER_RIGHT) {
					r = (maxRows - 1) - rRel;
					c = (maxCols - 1) - cRel;
				} else if (castleNum == CASTLE_UPPER_LEFT) {
					r = rRel;
					c = cRel;
				} else {
					r = rRel;
					c = (maxCols - 1) - cRel;
				}
				playFieldTiles[r][c].description.tileNumber = 0;
			}
		}
		WaitBlit();
	}
	else if (stage == 1) {
		/* STAGE 1: Wall Breach & Merlon Collapse (T=1)
		 * Catastrophic detonation along the main horizontal wall band (rRel 2..4, cRel 0..6). */
		WORD minCol = startCol;
		WORD maxCol = endCol;
		WORD minRow, maxRow;

		if (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) {
			minRow = maxRows - 5;
			maxRow = maxRows - 3;
		} else {
			minRow = 2;
			maxRow = 4;
		}

		/* 1. Restore natural landscape under horizontal wall band on both double buffers */
		WORD blitX = minCol * 16;
		WORD blitY = minRow * 16;
		WORD blitW = (maxCol - minCol + 1) * 16;
		WORD blitH = (maxRow - minRow + 1) * 16;

		copyLandscapeRect(blitX, blitY, blitW, blitH, hiddenRastPorts[0]);
		copyLandscapeRect(blitX, blitY, blitW, blitH, hiddenRastPorts[1]);

		/* 2. Assign horizontal wall ruin rubble tiles and render to both double buffers */
		for (WORD rRel = 2; rRel <= 4; rRel++) {
			for (WORD cRel = 0; cRel <= 6; cRel++) {
				WORD r, c;
				if (castleNum == CASTLE_LOWER_LEFT) {
					r = (maxRows - 1) - rRel;
					c = cRel;
				} else if (castleNum == CASTLE_LOWER_RIGHT) {
					r = (maxRows - 1) - rRel;
					c = (maxCols - 1) - cRel;
				} else if (castleNum == CASTLE_UPPER_LEFT) {
					r = rRel;
					c = cRel;
				} else {
					r = rRel;
					c = (maxCols - 1) - cRel;
				}

				Tile *t = &playFieldTiles[r][c];
				int assignedTile = 11;

				if (rRel == 4) {
					if (cRel == 3) assignedTile = rubbleBase + 3;      /* Scattered gravel */
					else if (cRel == 5) assignedTile = rubbleBase + 1; /* Tumbled pinnacle boulder */
				} else if (rRel == 3) {
					if (cRel <= 1) assignedTile = rubbleBase + 3;      /* Low jagged footing */
					else if (cRel == 2 || cRel == 3) assignedTile = 11; /* Catastrophic breach */
					else if (cRel == 4) assignedTile = rubbleBase + 0; /* Colossal boulder */
					else if (cRel == 5) assignedTile = rubbleBase + 1; /* Corner tower heap */
					else if (cRel == 6) assignedTile = rubbleBase + 3; /* Scattered gravel */
				} else if (rRel == 2) {
					if (cRel == 0) assignedTile = rubbleBase + 3;      /* Low foundation footing */
					else if (cRel == 1) assignedTile = rubbleBase + 2; /* Blast crater */
					else if (cRel == 2) assignedTile = 11;              /* Open passage */
					else if (cRel == 3) assignedTile = rubbleBase + 1; /* Split masonry */
					else if (cRel == 4) assignedTile = rubbleBase + 0; /* Colossal boulder */
					else if (cRel == 5) assignedTile = rubbleBase + 1; /* Tumbled masonry */
				}

				t->description.tileNumber = assignedTile;
				if (assignedTile != 11 && assignedTile != 0) {
					drawTileTo(t, hiddenRastPorts[0]);
					drawTileTo(t, hiddenRastPorts[1]);
				}
			}
		}
		WaitBlit();
	}
	else if (stage == 2) {
		/* STAGE 2: Curtain Wall & Tower Base Demolition (T=2)
		 * Final collapse of vertical curtain wall and corner tower base (rRel 0..1, cRel 3..6). */
		WORD minCol, maxCol, minRow, maxRow;

		if (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) {
			minCol = 3;
			maxCol = 6;
		} else {
			minCol = maxCols - 1 - 6;
			maxCol = maxCols - 1 - 3;
		}

		if (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_LOWER_RIGHT) {
			minRow = maxRows - 2;
			maxRow = maxRows - 1;
		} else {
			minRow = 0;
			maxRow = 1;
		}

		/* 1. Restore natural landscape under vertical wall band on both double buffers */
		WORD blitX = minCol * 16;
		WORD blitY = minRow * 16;
		WORD blitW = (maxCol - minCol + 1) * 16;
		WORD blitH = (maxRow - minRow + 1) * 16;

		copyLandscapeRect(blitX, blitY, blitW, blitH, hiddenRastPorts[0]);
		copyLandscapeRect(blitX, blitY, blitW, blitH, hiddenRastPorts[1]);

		/* 2. Assign vertical wall ruin rubble tiles and render to both double buffers */
		for (WORD rRel = 0; rRel <= 1; rRel++) {
			for (WORD cRel = 3; cRel <= 6; cRel++) {
				WORD r, c;
				if (castleNum == CASTLE_LOWER_LEFT) {
					r = (maxRows - 1) - rRel;
					c = cRel;
				} else if (castleNum == CASTLE_LOWER_RIGHT) {
					r = (maxRows - 1) - rRel;
					c = (maxCols - 1) - cRel;
				} else if (castleNum == CASTLE_UPPER_LEFT) {
					r = rRel;
					c = cRel;
				} else {
					r = rRel;
					c = (maxCols - 1) - cRel;
				}

				Tile *t = &playFieldTiles[r][c];
				int assignedTile = 11;

				if (rRel == 1) {
					if (cRel == 3) assignedTile = rubbleBase + 2;      /* Blast crater */
					else if (cRel == 4) assignedTile = rubbleBase + 3; /* Low broken footing */
					else if (cRel == 5) assignedTile = rubbleBase + 0; /* Shattered tower base */
					else if (cRel == 6) assignedTile = rubbleBase + 3; /* Scattered gravel */
				} else if (rRel == 0) {
					if (cRel == 4) assignedTile = rubbleBase + 3;      /* Low chipped footing */
					else if (cRel == 5) assignedTile = rubbleBase + 1; /* Tumbled rocks */
				}

				t->description.tileNumber = assignedTile;
				if (assignedTile != 11 && assignedTile != 0) {
					drawTileTo(t, hiddenRastPorts[0]);
					drawTileTo(t, hiddenRastPorts[1]);
				}
			}
		}

		/* 3. Re-draw burned sanctum edges for seamless blending with newly placed rubble */
		drawBurnedSanctum(castleNum, hiddenRastPorts[0]);
		drawBurnedSanctum(castleNum, hiddenRastPorts[1]);
		WaitBlit();
	}
}

/**
 * Maps a castle-relative cell (rRel 0..4, cRel 0..6) to its post-demolition ruin tile.
 */
static int getRuinTileForCell(WORD rRel, WORD cRel, int rubbleBase) {
	if (rRel == 4) {
		if (cRel == 3) return rubbleBase + 3;      /* Scattered gravel */
		if (cRel == 5) return rubbleBase + 1;      /* Tumbled pinnacle boulder */
		return 11;
	}
	if (rRel == 3) {
		if (cRel <= 1) return rubbleBase + 3;      /* Low jagged footing */
		if (cRel == 2 || cRel == 3) return 11;     /* Catastrophic breach */
		if (cRel == 4) return rubbleBase + 0;      /* Colossal boulder */
		if (cRel == 5) return rubbleBase + 1;      /* Corner tower heap */
		if (cRel == 6) return rubbleBase + 3;      /* Scattered gravel */
		return 11;
	}
	if (rRel == 2) {
		if (cRel == 0) return rubbleBase + 3;      /* Low foundation footing */
		if (cRel == 1) return rubbleBase + 2;      /* Blast crater */
		if (cRel == 2) return 11;                  /* Open passage */
		if (cRel == 3) return rubbleBase + 1;      /* Split masonry */
		if (cRel == 4) return rubbleBase + 0;      /* Colossal boulder */
		if (cRel == 5) return rubbleBase + 1;      /* Tumbled masonry */
		return 11;
	}
	if (rRel == 1) {
		if (cRel == 3) return rubbleBase + 2;      /* Blast crater */
		if (cRel == 4) return rubbleBase + 3;      /* Low broken footing */
		if (cRel == 5) return rubbleBase + 0;      /* Shattered tower base */
		if (cRel == 6) return rubbleBase + 3;      /* Scattered gravel */
		return 11;
	}
	if (rRel == 0) {
		if (cRel == 4) return rubbleBase + 3;      /* Low chipped footing */
		if (cRel == 5) return rubbleBase + 1;      /* Tumbled rocks */
		return 11;
	}
	return 11;
}

/**
 * Demolishes the castle's inner sanctum immediately on detonation:
 * clears all quadrant collisions so active balls pass freely, restores
 * landscape under the 48x32 sanctum, and renders the charred blast crater.
 */
void demolishCastleSanctum(short castleNum) {
	demolishCastleStage(castleNum, 0);
}

/**
 * Per-tile distance-sorted shockwave demolition.
 * Any surviving castle wall or merlon tile whose center lies within `radius`
 * pixels of the sanctum blast origin shatters into ruin rubble on the exact
 * frame the expanding shockwave crosses it.
 *
 * Returns the number of shattered tiles reported in outPopX/outPopY (up to maxPops).
 */
short demolishCastleAtRadius(short castleNum, WORD radius, WORD *outPopX, WORD *outPopY, short maxPops) {
	if (castleNum < 0 || castleNum > 3 || radius <= 0) return 0;

	WORD maxCols = (WORD)(resolutionX >> 4);
	WORD maxRows = (WORD)(resolutionY >> 4);
	int rubbleBase = getRubbleBaseTile();

	WORD originX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 24 : (WORD)(resolutionX - 24);
	WORD originY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 16 : (WORD)(resolutionY - 16);

	short popCount = 0;
	BOOL anyChanged = FALSE;

	for (WORD rRel = 0; rRel <= 4; rRel++) {
		for (WORD cRel = 0; cRel <= 6; cRel++) {
			/* Skip 48x32 inner sanctum (handled by demolishCastleSanctum) */
			if (rRel <= 1 && cRel <= 2) continue;

			WORD r, c;
			if (castleNum == CASTLE_LOWER_LEFT) {
				r = (WORD)((maxRows - 1) - rRel);
				c = cRel;
			} else if (castleNum == CASTLE_LOWER_RIGHT) {
				r = (WORD)((maxRows - 1) - rRel);
				c = (WORD)((maxCols - 1) - cRel);
			} else if (castleNum == CASTLE_UPPER_LEFT) {
				r = rRel;
				c = cRel;
			} else {
				r = rRel;
				c = (WORD)((maxCols - 1) - cRel);
			}

			Tile *t = &playFieldTiles[r][c];
			int curTile = t->description.tileNumber;

			/* Skip tiles already cleared or already converted to ruin rubble */
			if (curTile == 0 || curTile == 11) continue;
			if (curTile >= rubbleBase && curTile < rubbleBase + NUM_RUBBLE_TILES) continue;

			WORD tileCenterX = (WORD)((c << 4) + 8);
			WORD tileCenterY = (WORD)((r << 4) + 8);
			WORD adx = (tileCenterX >= originX) ? (WORD)(tileCenterX - originX) : (WORD)(originX - tileCenterX);
			WORD ady = (tileCenterY >= originY) ? (WORD)(tileCenterY - originY) : (WORD)(originY - tileCenterY);
			/* Fast zero-multiply octagonal distance approximation (within ~4% of Euclidean) */
			WORD octDist = (adx >= ady) ? (WORD)(adx + (ady >> 1)) : (WORD)(ady + (adx >> 1));

			if (octDist <= radius) {
				int assignedTile = getRuinTileForCell(rRel, cRel, rubbleBase);
				WORD tx = (WORD)(c << 4);
				WORD ty = (WORD)(r << 4);

				t->description.tileNumber = assignedTile;
				t->health = 0;
				t->description.collisionArea.minX = 0;
				t->description.collisionArea.maxX = 0;
				t->description.collisionArea.minY = 0;
				t->description.collisionArea.maxY = 0;

				if (assignedTile != 11 && assignedTile != 0) {
					/* drawTileTo() already restores the 16x16 landscape behind rubble tiles */
					drawTileTo(t, hiddenRastPorts[0]);
					drawTileTo(t, hiddenRastPorts[1]);
				} else {
					copyLandscapeRect(tx, ty, 16, 16, hiddenRastPorts[0]);
					copyLandscapeRect(tx, ty, 16, 16, hiddenRastPorts[1]);
				}

				anyChanged = TRUE;

				if (outPopX && outPopY && popCount < maxPops) {
					outPopX[popCount] = tileCenterX;
					outPopY[popCount] = tileCenterY;
					popCount++;
					if (popCount >= maxPops) {
						goto done_demolish;
					}
				}
			}
		}
	}

done_demolish:
	if (anyChanged) {
		WaitBlit();
	}

	return popCount;
}

/**
 * Convenience helper to immediately execute all 3 demolition stages in order.
 * Used for non-animated paths or instant castle clearing.
 */
void clearCastleWalls(short castleNum) {
	demolishCastleStage(castleNum, 0);
	demolishCastleStage(castleNum, 1);
	demolishCastleStage(castleNum, 2);
}

void breakStone(struct Ball *ball, Tile *tile) {
	if (ball->stoneexplosion == BALL_EXPLOSION_TIME) {
		ball->hitTile = tile;
		playHit();
		/* Keep 32x32 explosion cleanly within screen bounds (prevents barrel shifter overflow at border) */
		if (ball->posX > resolutionX - BALL_WIDTH) {
			ball->posX = resolutionX - BALL_WIDTH;
		}
		if (ball->posX < 0) {
			ball->posX = 0;
		}
		if (ball->posY > resolutionY - BALL_HEIGHT) {
			ball->posY = resolutionY - BALL_HEIGHT;
		}
		if (ball->posY < 0) {
			ball->posY = 0;
		}
		setBallPosition(ball);
		changeBallToImage(ball, ball->hit[0]);
		if (tile != NULL) {
			if (ball->bombflag != 0) {
				/* Hit by a bomb: takes out tile immediately */
				destroyTile(tile);
			} else {
				/* Hit by regular ball: reduces health by 50% (10 points of max 20) */
				short vx = ball->lastVelocityX;
				short vy = ball->lastVelocityY;
				UBYTE hitDir;
				if (abs(vy) >= abs(vx)) {
					hitDir = (vy > 0) ? DAMAGE_DIR_TOP : DAMAGE_DIR_BOTTOM;
				} else {
					hitDir = (vx > 0) ? DAMAGE_DIR_LEFT : DAMAGE_DIR_RIGHT;
				}
				damageTile(tile, 10, hitDir);
			}
		}
	} else if (ball->stoneexplosion == 25) {
		changeBallToImage(ball, ball->hit[1]);
	} else if (ball->stoneexplosion == 20) {
		changeBallToImage(ball, ball->hit[2]);
	} else if (ball->stoneexplosion == 15) {
		changeBallToImage(ball, ball->hit[3]);
	} else if (ball->stoneexplosion == 10) {
		changeBallToImage(ball, ball->hit[4]);
	} else if (ball->stoneexplosion == 5) {
		changeBallToImage(ball, ball->hit[5]);
	}

	if(--ball->stoneexplosion < 1) {
		ball->bombflag = 0;
		hitReflect(ball);
	}
}

void castleDestroyed(short castleNum, struct RastPort *rp) {
	castles[castleNum].joyState = 0;
	castles[castleNum].isDestroyed = TRUE;
	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		if(ball[i].hold == castleNum) {
			ball[i].hold = CASTLE_NONE;
			ball[i].release = 0;
			ball[i].collisionDelay = 12;
			/* Safely launch the held ball back into the arena so it is not lost */
			if(castleNum == CASTLE_LOWER_LEFT) {
				ball[i].posX = 24;
				ball[i].posY = resolutionY - 40;
				changeBallTo(&ball[i], DIR_UP_RIGHT);
			} else if(castleNum == CASTLE_LOWER_RIGHT) {
				ball[i].posX = resolutionX - 40;
				ball[i].posY = resolutionY - 40;
				changeBallTo(&ball[i], DIR_UP_LEFT);
			} else if(castleNum == CASTLE_UPPER_LEFT) {
				ball[i].posX = 24;
				ball[i].posY = 24;
				changeBallTo(&ball[i], DIR_DOWN_RIGHT);
			} else {
				ball[i].posX = resolutionX - 40;
				ball[i].posY = 24;
				changeBallTo(&ball[i], DIR_DOWN_LEFT);
			}
			setBallPosition(&ball[i]);
		}
	}
	if (castles[castleNum].bob) {
		changeImage(castles[castleNum].bob, castles[castleNum].empty);
	}
	castles[castleNum].remainingBombs = 0;

	/* Trigger dramatic multi-explosion cascading sequence with screen flash and audio;
	 * each explosion phase calls demolishCastleStage() to collapse walls progressively */
	startCastleExplosionSequence(castleNum);

	if (ballinplay < (NUMBER_OF_BALLS - 1)) {
		ballinplay++;
		if(castleNum == CASTLE_LOWER_LEFT) {
			ball[ballinplay].posX = 24;
			ball[ballinplay].posY = resolutionY - 40;
			changeBallTo(&ball[ballinplay], DIR_UP_RIGHT);
		} else if(castleNum == CASTLE_LOWER_RIGHT) {
			ball[ballinplay].posX = resolutionX - 40;
			ball[ballinplay].posY = resolutionY - 40;
			changeBallTo(&ball[ballinplay], DIR_UP_LEFT);
		} else if(castleNum == CASTLE_UPPER_LEFT) {
			ball[ballinplay].posX = 24;
			ball[ballinplay].posY = 24;
			changeBallTo(&ball[ballinplay], DIR_DOWN_RIGHT);
		} else {
			ball[ballinplay].posX = resolutionX - 40;
			ball[ballinplay].posY = 24;
			changeBallTo(&ball[ballinplay], DIR_DOWN_LEFT);
		}
		setBallPosition(&ball[ballinplay]);
	}
	checkRoundOver();
}

/**
 * Checks if the ball has breached into any active castle's inner sanctum.
 * Supports both standard bounding box and optional pixel-perfect detection.
 * Inner sanctum is the 48x32 floor in each corner where the King sits.
 */
void isAnyCastleDestroyed(struct Ball *ball, struct RastPort *rp) {
	if (!ball || ball->hold != CASTLE_NONE || ball->stoneexplosion > 0) {
		return;
	}

	for (short i = 0; i < 4; i++) {
		if (castles[i].isDestroyed) {
			continue;
		}

		BOOL hit = FALSE;

		if (pixelPerfectCollision) {
			/* Pixel-perfect detection: broadphase BOB overlap followed by mask bit test */
			if (ball->posX < castles[i].innerSanctum.maxX &&
			    ball->posX + BALL_WIDTH > castles[i].innerSanctum.minX &&
			    ball->posY < castles[i].innerSanctum.maxY &&
			    ball->posY + BALL_HEIGHT > castles[i].innerSanctum.minY) {
				if (ball->bob && ball->bob->sourceMask) {
					WORD xStart = (ball->posX > castles[i].innerSanctum.minX) ? ball->posX : castles[i].innerSanctum.minX;
					WORD xEnd   = (ball->posX + BALL_WIDTH < castles[i].innerSanctum.maxX) ? (ball->posX + BALL_WIDTH) : castles[i].innerSanctum.maxX;
					WORD yStart = (ball->posY > castles[i].innerSanctum.minY) ? ball->posY : castles[i].innerSanctum.minY;
					WORD yEnd   = (ball->posY + BALL_HEIGHT < castles[i].innerSanctum.maxY) ? (ball->posY + BALL_HEIGHT) : castles[i].innerSanctum.maxY;

					const UWORD *bMaskBase = (const UWORD *)ball->bob->sourceMask;
					WORD bWordWidth = ball->bob->wordWidth;

					for (WORD y = yStart; y < yEnd && !hit; y++) {
						WORD by = y - ball->posY;
						const UWORD *bRow = bMaskBase + (by * ball->bob->depth * bWordWidth);
						for (WORD x = xStart; x < xEnd; x++) {
							WORD bx = x - ball->posX;
							if (bRow[bx >> 4] & (0x8000 >> (bx & 15))) {
								hit = TRUE;
								break;
							}
						}
					}
				} else {
					hit = TRUE;
				}
			}
		} else {
			/* Standard bounding-box collision: 12x12 ball core vs 48x32 inner sanctum */
			short bLeft   = ball->posX + 10;
			short bRight  = ball->posX + 22;
			short bTop    = ball->posY + 10;
			short bBottom = ball->posY + 22;

			if (bLeft < castles[i].innerSanctum.maxX &&
			    bRight > castles[i].innerSanctum.minX &&
			    bTop < castles[i].innerSanctum.maxY &&
			    bBottom > castles[i].innerSanctum.minY) {
				hit = TRUE;
			}
		}

		if (hit) {
			ball->lastVelocityX = ball->velocityX;
			ball->lastVelocityY = ball->velocityY;
			ball->bombflag = 0;
			ball->release = 0;
			ball->stoneexplosion = BALL_EXPLOSION_TIME;
			breakStone(ball, NULL);
			castleDestroyed(i, rp);
			return;
		}
	}
}

/**
 * Renders the 48x32 medieval interior wooden floor for the castle's inner sanctum.
 * Both minX=0 and minX=272 are 16-pixel word-aligned, allowing direct word copies
 * with zero bit-shifting and zero Chip RAM allocations.
 */
static void drawWoodFloor(short castleNum, struct RastPort *rp) {
	if (castleNum < 0 || castleNum > 3 || !rp || !rp->BitMap) return;

	WORD minX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 0 : 272;
	WORD minY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 0 : (resolutionY - 32);
	WORD startWord = minX >> 4; /* minX / 16: exactly 0 or 17 */
	WORD wordsPerRow = rp->BitMap->BytesPerRow >> 1;

	for (WORD p = 0; p < rp->BitMap->Depth && p < WOOD_FLOOR_DEPTH; p++) {
		PLANEPTR plane = rp->BitMap->Planes[p];
		if (!plane) continue;
		const UWORD *src = woodFloorImage + (p * WOOD_FLOOR_PLANE_WORDS);

		for (WORD y = 0; y < WOOD_FLOOR_HEIGHT; y++) {
			UWORD *dest = ((UWORD *)plane) + ((minY + y) * wordsPerRow) + startWord;
			dest[0] = src[y * 3 + 0];
			dest[1] = src[y * 3 + 1];
			dest[2] = src[y * 3 + 2];
		}
	}
}

/**
 * Renders a 24x20 5-plane planar helmet directly into the destination BitMap
 * using direct CPU bit-shifting with dynamic transparent masking.
 * Preserves the underlying medieval wooden floor wherever helmet pixels are 0.
 */
void drawHelmetToRastPort(struct RastPort *rp, const UWORD *planarData, WORD startX, WORD startY) {
	if (!rp || !rp->BitMap || !planarData) return;

	WORD shift = startX & 7;
	WORD startByte = startX >> 3;
	WORD bytesPerRow = rp->BitMap->BytesPerRow;

	for (WORD y = 0; y < HELMET_HEIGHT; y++) {
		/* Calculate composite mask for this line: only opaque helmet pixels become 1 */
		ULONG rowMask = 0;
		for (WORD p = 0; p < rp->BitMap->Depth && p < HELMET_DEPTH; p++) {
			const UWORD *src = planarData + (p * HELMET_PLANE_WORDS);
			ULONG rowData = ((ULONG)src[y * 2] << 16) | (ULONG)src[y * 2 + 1];
			rowMask |= rowData;
		}

		ULONG shiftedMask = rowMask >> shift;
		ULONG invMask = ~shiftedMask;

		for (WORD p = 0; p < rp->BitMap->Depth && p < HELMET_DEPTH; p++) {
			PLANEPTR plane = rp->BitMap->Planes[p];
			if (!plane) continue;
			const UWORD *src = planarData + (p * HELMET_PLANE_WORDS);
			ULONG rowData = ((ULONG)src[y * 2] << 16) | (ULONG)src[y * 2 + 1];
			ULONG shifted = rowData >> shift;
			UBYTE *dest = plane + ((startY + y) * bytesPerRow) + startByte;

			dest[0] = (dest[0] & (UBYTE)(invMask >> 24)) | (UBYTE)(shifted >> 24);
			dest[1] = (dest[1] & (UBYTE)(invMask >> 16)) | (UBYTE)(shifted >> 16);
			dest[2] = (dest[2] & (UBYTE)(invMask >> 8))  | (UBYTE)(shifted >> 8);
			dest[3] = (dest[3] & (UBYTE)invMask)         | (UBYTE)shifted;
		}
	}
}

/**
 * Draws a 3x4 pixel mini bomb icon with bright metallic rim, white glint,
 * dark iron core, and glowing yellow fuse spark for high readability on dark wood.
 */
static void drawTinyBomb(struct RastPort *rp, WORD x, WORD y) {
	/* Spark at top: Pen 18 (yellow 0xff3) */
	SetAPen(rp, 18);
	WritePixel(rp, x + 1, y);

	/* Upper bomb rim + specular glint: Pen 15 (steel), Pen 17 (white), Pen 2 (grey) */
	SetAPen(rp, 15);
	WritePixel(rp, x, y + 1);
	SetAPen(rp, 17);
	WritePixel(rp, x + 1, y + 1);
	SetAPen(rp, 2);
	WritePixel(rp, x + 2, y + 1);

	/* Bomb midsection: Pen 2 (grey) flanking Pen 3 (black iron core) */
	SetAPen(rp, 2);
	WritePixel(rp, x, y + 2);
	SetAPen(rp, 3);
	WritePixel(rp, x + 1, y + 2);
	SetAPen(rp, 2);
	WritePixel(rp, x + 2, y + 2);

	/* Bomb base rim: Pen 2 (grey) */
	SetAPen(rp, 2);
	WritePixel(rp, x + 1, y + 3);
}

/**
 * Renders all available bombs for a given castle on the medieval wooden floor.
 */
void drawBombCounter(short castleNum, struct RastPort *rp) {
	if (castleNum < 0 || castleNum > 3 || !rp || castles[castleNum].isDestroyed) return;

	WORD minX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 0 : 272;
	WORD minY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 0 : (resolutionY - 32);
	WORD bombY = minY + 25;

	/* Restore medieval wooden floor behind the entire bomb counter bar */
	for (WORD dy = 0; dy < 4; dy++) {
		for (WORD dx = 6; dx <= 42; dx++) {
			SetAPen(rp, woodFloorPixels[25 + dy][dx]);
			WritePixel(rp, minX + dx, minY + 25 + dy);
		}
	}

	for (short i = 0; i < castles[castleNum].remainingBombs; i++) {
		drawTinyBomb(rp, minX + 7 + i * 4, bombY);
	}
}

/**
 * Erases a single bomb icon on both double-buffers when a bomb is thrown,
 * restoring the medieval wooden floor pattern underneath it.
 */
void eraseBombIcon(short castleNum, short bombIndex) {
	if (castleNum < 0 || castleNum > 3 || bombIndex < 0 || bombIndex >= 9) return;

	WORD minX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 0 : 272;
	WORD minY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 0 : (resolutionY - 32);
	WORD localX = 7 + bombIndex * 4;

	WaitBlit();
	for (int db = 0; db < 2; db++) {
		if (hiddenRastPorts[db]) {
			for (WORD dy = 0; dy < 4; dy++) {
				for (WORD dx = 0; dx < 4; dx++) {
					SetAPen(hiddenRastPorts[db], woodFloorPixels[25 + dy][localX + dx]);
					WritePixel(hiddenRastPorts[db], minX + localX + dx, minY + 25 + dy);
				}
			}
		}
	}
}

/**
 * Renders the 48x32 burned-out, destroyed medieval inner sanctum floor.
 * Directly copies charred, soot-covered, destroyed planar floor data
 * with organic feathered mask into the inner sanctum area.
 */
void drawBurnedSanctum(short castleNum, struct RastPort *rp) {
	if (castleNum < 0 || castleNum > 3 || !rp || !rp->BitMap) return;

	WORD minX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 0 : 272;
	WORD minY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 0 : (resolutionY - 32);
	WORD startWord = minX >> 4; /* minX / 16: exactly 0 or 17 */
	WORD wordsPerRow = rp->BitMap->BytesPerRow >> 1;

	WaitBlit();
	const UWORD *maskPlane = burnedFloorMask[castleNum];
	for (WORD p = 0; p < rp->BitMap->Depth && p < BURNED_FLOOR_DEPTH; p++) {
		PLANEPTR plane = rp->BitMap->Planes[p];
		if (!plane) continue;
		const UWORD *src = burnedFloorImage[castleNum] + (p * BURNED_FLOOR_PLANE_WORDS);

		for (WORD y = 0; y < BURNED_FLOOR_HEIGHT; y++) {
			UWORD *dest = ((UWORD *)plane) + ((minY + y) * wordsPerRow) + startWord;
			UWORD m0 = maskPlane[y * 3 + 0];
			UWORD m1 = maskPlane[y * 3 + 1];
			UWORD m2 = maskPlane[y * 3 + 2];
			dest[0] = (dest[0] & ~m0) | (src[y * 3 + 0] & m0);
			dest[1] = (dest[1] & ~m1) | (src[y * 3 + 1] & m1);
			dest[2] = (dest[2] & ~m2) | (src[y * 3 + 2] & m2);
		}
	}
}

/**
 * Renders the inner sanctum for a castle.
 * If the castle is destroyed, renders the organic charred blast ruin.
 * If intact, renders the medieval wooden floor, player helmet, and bomb counter.
 */
void drawInnerSanctum(short castleNum, struct RastPort *rp) {
	if (castleNum < 0 || castleNum > 3 || !rp) return;

	if (castles[castleNum].isDestroyed) {
		drawBurnedSanctum(castleNum, rp);
		return;
	}

	WORD minX = (castleNum == CASTLE_LOWER_LEFT || castleNum == CASTLE_UPPER_LEFT) ? 0 : 272;
	WORD minY = (castleNum == CASTLE_UPPER_LEFT || castleNum == CASTLE_UPPER_RIGHT) ? 0 : (resolutionY - 32);

	WaitBlit();
	drawWoodFloor(castleNum, rp);
	drawHelmetToRastPort(rp, helmetImages[castleNum], minX + 12, minY + 3);
	drawBombCounter(castleNum, rp);
}

/**
 * Restores inner sanctum area (wood floor or burned ruin) during BOB erase.
 */
void restoreSanctumFloor(short castleNum, struct RastPort *rp) {
	drawInnerSanctum(castleNum, rp);
}

/**
 * Renders helmets and bomb counters for all 4 castles onto the specified RastPort.
 */
void drawAllInnerSanctums(struct RastPort *rp) {
	for (short i = 0; i < 4; i++) {
		drawInnerSanctum(i, rp);
	}
}


